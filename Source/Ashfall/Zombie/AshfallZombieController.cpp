#include "Zombie/AshfallZombieController.h"
#include "Zombie/AshfallZombieDefinition.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallLog.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Player/AshfallCharacter.h"
#include "TimerManager.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	constexpr float ThinkIntervalSeconds = 0.25f;
	constexpr float ArriveToleranceCm = 120.f;
	constexpr float RepathDistanceCm = 100.f;
	constexpr float EyeHeightCm = 70.f;
}

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarZombieDebug(
	TEXT("Ashfall.DebugZombieAI"), 0,
	TEXT("1 draws state, target and points of interest over every zombie (server)."), ECVF_Default);
#endif

AAshfallZombieController::AAshfallZombieController()
{
	PrimaryActorTick.bCanEverTick = false;
	bWantsPlayerState = false;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("Hearing"));
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;   // teams are decided by the health component
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	HearingConfig->HearingRange = 6000.f;
	HearingConfig->SetMaxAge(2.f);

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	Perception->ConfigureSense(*HearingConfig);
	Perception->SetDominantSense(HearingConfig->GetSenseImplementation());
	SetPerceptionComponent(*Perception);
}

void AAshfallZombieController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	AAshfallZombieCharacter* Zombie = Cast<AAshfallZombieCharacter>(InPawn);
	Definition = Zombie ? Zombie->Definition.Get() : nullptr;
	if (!Zombie || !Definition)
	{
		return;   // a zombie without a definition stands still
	}
	Home = Zombie->GetActorLocation();

	HearingConfig->HearingRange = Definition->HearingRangeCm;
	GetPerceptionComponent()->ConfigureSense(*HearingConfig);
	GetPerceptionComponent()->RequestStimuliListenerUpdate();
	GetPerceptionComponent()->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AAshfallZombieController::HandlePerception);

	const double Now = GetWorld()->GetTimeSeconds();
	StateSince = Now;
	NextWanderTime = Now + FMath::FRandRange(Definition->WanderPauseSeconds.X, Definition->WanderPauseSeconds.Y);
	// start the timers at a random offset so a crowd does not think in the same frame
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &AAshfallZombieController::Think, ThinkIntervalSeconds, true,
		FMath::FRandRange(0.f, ThinkIntervalSeconds));
}

void AAshfallZombieController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	StopMovement();
	Super::OnUnPossess();
	Destroy();   // the zombie is dead (or gone); the corpse needs no brain
}

// ---------------------------------------------------------------- senses

bool AAshfallZombieController::IsValidTarget(const AActor* Candidate) const
{
	return IsValid(Candidate) && Candidate != GetPawn() && UAshfallHealthComponent::IsAliveActor(Candidate)
		&& !UAshfallHealthComponent::AreAllies(GetPawn(), Candidate);
}

AActor* AAshfallZombieController::FindVisiblePlayer() const
{
	const APawn* Body = GetPawn();
	if (!Body || !Definition)
	{
		return nullptr;
	}
	const FVector Eyes = Body->GetActorLocation() + FVector(0.f, 0.f, EyeHeightCm);
	const FVector Forward = Body->GetActorForwardVector().GetSafeNormal2D();
	const float CosHalfAngle = FMath::Cos(FMath::DegreesToRadians(Definition->SightHalfAngleDeg));

	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AAshfallCharacter> It(GetWorld()); It; ++It)
	{
		AAshfallCharacter* Candidate = *It;
		if (!IsValidTarget(Candidate))
		{
			continue;
		}
		const FVector Delta = Candidate->GetActorLocation() - Body->GetActorLocation();
		const float DistSq = Delta.SizeSquared();
		const bool bVeryClose = DistSq <= FMath::Square(Definition->NoticeRadiusCm);
		bool bSeen = false;
		if (!bVeryClose)
		{
			if (DistSq > FMath::Square(Definition->SightRangeCm) || FVector::DotProduct(Forward, Delta.GetSafeNormal2D()) < CosHalfAngle)
			{
				continue;
			}
		}
		bSeen = bVeryClose || LineOfSightTo(Candidate, Eyes);
		if (bSeen && DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}

void AAshfallZombieController::HandlePerception(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Definition || !Stimulus.WasSuccessfullySensed() || !IsValidTarget(Actor))
	{
		return;
	}
	if (Stimulus.Type != UAISense::GetSenseID<UAISense_Hearing>() || Stimulus.Strength < Definition->HearingMinLoudness)
	{
		return;
	}
	// a chase is not interrupted by a noise; everything else goes to look
	if (CurrentState != EAshfallZombieState::Chase && CurrentState != EAshfallZombieState::Stagger)
	{
		StartInvestigate(Stimulus.StimulusLocation);
	}
}

// ---------------------------------------------------------------- decisions

void AAshfallZombieController::Think()
{
	AAshfallZombieCharacter* Zombie = GetZombie();
	if (!Zombie || !Definition || Zombie->IsZombieDead())
	{
		return;
	}
	const EAshfallZombieState BodyState = Zombie->GetZombieState();
	if (BodyState == EAshfallZombieState::Stagger)
	{
		return;   // the body holds itself still; the next think after the stagger picks up
	}
	if (BodyState != CurrentState)
	{
		Zombie->SetZombieState(CurrentState);   // after a stagger the body is back to Idle; give it the brain's state again
	}
	const double Now = GetWorld()->GetTimeSeconds();

	// seeing a player starts or keeps the chase whatever the zombie was doing
	if (AActor* Seen = FindVisiblePlayer())
	{
		LastSeenTime = Now;
		if (CurrentState != EAshfallZombieState::Chase || Target.Get() != Seen)
		{
			StartChase(Seen);
		}
	}

	switch (CurrentState)
	{
	case EAshfallZombieState::Chase: ThinkChase(Now); break;
	case EAshfallZombieState::Investigate: ThinkInvestigate(Now); break;
	case EAshfallZombieState::Search: ThinkSearch(Now); break;
	default: ThinkWander(Now); break;
	}
#if !UE_BUILD_SHIPPING
	DrawDebug(Now);
#endif
}

void AAshfallZombieController::EnterState(EAshfallZombieState NewState)
{
	CurrentState = NewState;
	StateSince = GetWorld()->GetTimeSeconds();
	bArrived = false;
	if (AAshfallZombieCharacter* Zombie = GetZombie())
	{
		Zombie->SetZombieState(NewState);
	}
}

void AAshfallZombieController::GoTo(const FVector& Where, float AcceptRadius)
{
	LastMoveGoal = Where;
	const EPathFollowingRequestResult::Type Result =
		MoveToLocation(Where, AcceptRadius, /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true, /*bProjectDestinationToNavigation*/ true);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		UE_LOG(LogAshfall, Warning, TEXT("%s: no path to %s (is there a navmesh there?)"), *GetNameSafe(GetPawn()), *Where.ToString());
	}
}

void AAshfallZombieController::StartChase(AActor* NewTarget)
{
	Target = NewTarget;
	Interest = NewTarget->GetActorLocation();
	EnterState(EAshfallZombieState::Chase);
	GetPathFollowingComponent()->AbortMove(*this, FPathFollowingResultFlags::NewRequest);
}

void AAshfallZombieController::StartInvestigate(const FVector& Where)
{
	Interest = Where;
	EnterState(EAshfallZombieState::Investigate);
	GoTo(Where, 80.f);
}

void AAshfallZombieController::StartSearch(const FVector& Where)
{
	Interest = Where;
	Target.Reset();
	EnterState(EAshfallZombieState::Search);
	GoTo(Where, 80.f);
}

void AAshfallZombieController::StartWander()
{
	Target.Reset();
	EnterState(EAshfallZombieState::Idle);
	StopMovement();
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(Definition->WanderPauseSeconds.X, Definition->WanderPauseSeconds.Y);
}

void AAshfallZombieController::ThinkChase(double Now)
{
	AActor* Current = Target.Get();
	if (!IsValidTarget(Current))
	{
		StartWander();   // the target died or went down: back to normal, the next think may find another player
		return;
	}
	if (Now - LastSeenTime > Definition->LoseTargetSeconds)
	{
		StartSearch(Interest);   // lost it: look where it was last seen
		return;
	}
	if (Now - LastSeenTime < ThinkIntervalSeconds * 2.0)
	{
		Interest = Current->GetActorLocation();   // updated only while the target is in view
	}
	if (GetMoveStatus() == EPathFollowingStatus::Idle || FVector::DistSquared(LastMoveGoal, Interest) > FMath::Square(RepathDistanceCm))
	{
		GoTo(Interest, Definition->ChaseStopDistanceCm);
	}
}

void AAshfallZombieController::ThinkInvestigate(double Now)
{
	if (!bArrived && GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		bArrived = true;   // there, or no way there: either way wait a little and give up
		StateSince = Now;
	}
	if (bArrived && Now - StateSince > Definition->InvestigateWaitSeconds)
	{
		StartWander();
	}
}

void AAshfallZombieController::ThinkSearch(double Now)
{
	if (!bArrived && GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		bArrived = true;
		StateSince = Now;
	}
	if (bArrived && Now - StateSince > Definition->SearchSeconds)
	{
		StartWander();
	}
}

void AAshfallZombieController::ThinkWander(double Now)
{
	if (GetMoveStatus() != EPathFollowingStatus::Idle || Now < NextWanderTime || Definition->WanderRadiusCm <= 0.f)
	{
		return;
	}
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Point;
	if (Nav && Nav->GetRandomReachablePointInRadius(Home, Definition->WanderRadiusCm, Point))
	{
		EnterState(EAshfallZombieState::Wander);
		GoTo(Point.Location, 60.f);
	}
	NextWanderTime = Now + FMath::FRandRange(Definition->WanderPauseSeconds.X, Definition->WanderPauseSeconds.Y);
	if (CurrentState == EAshfallZombieState::Wander && GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		CurrentState = EAshfallZombieState::Idle;   // no path
	}
}

// ---------------------------------------------------------------- debug

void AAshfallZombieController::DrawDebug(double Now) const
{
#if !UE_BUILD_SHIPPING
	const APawn* Body = GetPawn();
	if (!Body || CVarZombieDebug.GetValueOnGameThread() == 0)
	{
		return;
	}
	const UEnum* Names = StaticEnum<EAshfallZombieState>();
	const FVector Head = Body->GetActorLocation() + FVector(0.f, 0.f, 130.f);
	DrawDebugString(GetWorld(), Head, FString::Printf(TEXT("%s"), *Names->GetNameStringByValue(static_cast<int64>(CurrentState))),
		nullptr, FColor::Orange, ThinkIntervalSeconds * 1.2f, true, 1.f);
	if (CurrentState == EAshfallZombieState::Chase || CurrentState == EAshfallZombieState::Investigate || CurrentState == EAshfallZombieState::Search)
	{
		DrawDebugLine(GetWorld(), Body->GetActorLocation(), Interest, FColor::Orange, false, ThinkIntervalSeconds * 1.2f, 0, 2.f);
		DrawDebugSphere(GetWorld(), Interest, 30.f, 8, FColor::Orange, false, ThinkIntervalSeconds * 1.2f);
	}
#endif
}

#if !UE_BUILD_SHIPPING
#include "NavMesh/RecastNavMesh.h"
// Ashfall.DebugNavProbe [DelaySeconds] [Rebuild]: with Rebuild it first rebuilds the navmesh. Logs whether the navmesh exists and is built, and whether each zombie and the first
// player stand on it (server console).
static void RunNavProbe(UWorld* World, bool bRebuild)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Nav)
	{
		UE_LOG(LogAshfall, Warning, TEXT("NavProbe: no navigation system"));
		return;
	}
	if (bRebuild)
	{
		Nav->Build();
		UE_LOG(LogAshfall, Display, TEXT("NavProbe: rebuild requested"));
	}
	const ARecastNavMesh* Mesh = Cast<ARecastNavMesh>(Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate));
	UE_LOG(LogAshfall, Display, TEXT("NavProbe: navmesh %s, tiles %d, being built %d"), Mesh ? *Mesh->GetName() : TEXT("NONE"),
		Mesh ? Mesh->GetNavMeshTilesCount() : -1, Nav->IsNavigationBuildInProgress());
	const auto Probe = [&](const AActor* Actor)
	{
		FNavLocation Out;
		const bool bOn = Nav->ProjectPointToNavigation(Actor->GetActorLocation(), Out, FVector(100.f, 100.f, 250.f));
		UE_LOG(LogAshfall, Display, TEXT("NavProbe: %s at %s on navmesh: %d"), *Actor->GetName(), *Actor->GetActorLocation().ToString(), bOn);
	};
	for (TActorIterator<AAshfallZombieCharacter> It(World); It; ++It) { Probe(*It); }
	for (TActorIterator<AAshfallCharacter> It(World); It; ++It) { Probe(*It); }
}

static FAutoConsoleCommandWithWorldAndArgs CmdDebugNavProbe(
	TEXT("Ashfall.DebugNavProbe"), TEXT("Ashfall.DebugNavProbe [DelaySeconds]: log navmesh state at the zombies and the players (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		const float Delay = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
		const bool bRebuild = Args.Num() > 1 && Args[1].Equals(TEXT("Rebuild"), ESearchCase::IgnoreCase);
		if (Delay <= 0.f)
		{
			RunNavProbe(World, bRebuild);
			return;
		}
		TWeakObjectPtr<UWorld> Weak(World);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, bRebuild]() { if (Weak.IsValid()) { RunNavProbe(Weak.Get(), bRebuild); } }), Delay, false);
	}));
#endif
