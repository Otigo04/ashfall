#include "Zombie/AshfallZombieController.h"
#include "Zombie/AshfallZombieDefinition.h"
#include "Zombie/AshfallZombieSubsystem.h"

#include "Combat/AshfallHealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/AshfallNoise.h"
#include "Core/AshfallLog.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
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
	constexpr float AttackHeightCm = 120.f;          // no hits up or down a ledge
	constexpr float AttackStartHalfAngleDeg = 40.f;  // turns towards the victim before it swings
	constexpr float SwitchTargetAdvantageCm = 150.f; // another player must be this much closer to draw it away
	constexpr float AlertScatterCm = 120.f;          // the alerted ones do not all head for the same spot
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
	NormalTurnRate = Zombie->GetCharacterMovement()->RotationRate.Yaw;
	if (UAshfallHealthComponent* Health = Zombie->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDamaged.AddUniqueDynamic(this, &AAshfallZombieController::HandleDamaged);
	}

	HearingConfig->HearingRange = Definition->HearingRangeCm;
	GetPerceptionComponent()->ConfigureSense(*HearingConfig);
	GetPerceptionComponent()->RequestStimuliListenerUpdate();
	GetPerceptionComponent()->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AAshfallZombieController::HandlePerception);

	const double Now = GetWorld()->GetTimeSeconds();
	StateSince = Now;
	StartThinking();
}

void AAshfallZombieController::StartThinking()
{
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(Definition->WanderPauseSeconds.X, Definition->WanderPauseSeconds.Y);
	// start the timers at a random offset so a crowd does not think in the same frame
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &AAshfallZombieController::Think, ThinkIntervalSeconds, true,
		FMath::FRandRange(0.f, ThinkIntervalSeconds));
}

void AAshfallZombieController::SetAsleep(bool bNewAsleep)
{
	if (!Definition)
	{
		return;
	}
	GetPerceptionComponent()->SetSenseEnabled(UAISense_Hearing::StaticClass(), !bNewAsleep);
	if (bNewAsleep)
	{
		CancelAttack();
		GetWorldTimerManager().ClearTimer(ThinkTimer);
		StopMovement();
		Target.Reset();
		bResumeMove = false;
		CurrentState = EAshfallZombieState::Idle;
	}
	else
	{
		StartThinking();
	}
}

void AAshfallZombieController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	GetWorldTimerManager().ClearTimer(AttackTimer);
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

bool AAshfallZombieController::CanSee(const AActor* Candidate) const
{
	const APawn* Body = GetPawn();
	if (!Body || !Definition || !Candidate)
	{
		return false;
	}
	const FVector Delta = Candidate->GetActorLocation() - Body->GetActorLocation();
	const float DistSq = Delta.SizeSquared();
	if (DistSq <= FMath::Square(Definition->NoticeRadiusCm))
	{
		return true;
	}
	const float CosHalfAngle = FMath::Cos(FMath::DegreesToRadians(Definition->SightHalfAngleDeg));
	if (DistSq > FMath::Square(Definition->SightRangeCm)
		|| FVector::DotProduct(Body->GetActorForwardVector().GetSafeNormal2D(), Delta.GetSafeNormal2D()) < CosHalfAngle)
	{
		return false;
	}
	return LineOfSightTo(Candidate, Body->GetActorLocation() + FVector(0.f, 0.f, EyeHeightCm));
}

AActor* AAshfallZombieController::FindVisiblePlayer() const
{
	const APawn* Body = GetPawn();
	if (!Body || !Definition)
	{
		return nullptr;
	}
	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AAshfallCharacter> It(GetWorld()); It; ++It)
	{
		AAshfallCharacter* Candidate = *It;
		const float DistSq = FVector::DistSquared(Candidate->GetActorLocation(), Body->GetActorLocation());
		if (DistSq < BestDistSq && IsValidTarget(Candidate) && CanSee(Candidate))
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}

AActor* AAshfallZombieController::FindNearbyPlayer() const
{
	const APawn* Body = GetPawn();
	if (!Body || !Definition)
	{
		return nullptr;
	}
	const FVector Eyes = Body->GetActorLocation() + FVector(0.f, 0.f, EyeHeightCm);
	AActor* Best = nullptr;
	float BestDistSq = FMath::Square(Definition->SightRangeCm);
	for (TActorIterator<AAshfallCharacter> It(GetWorld()); It; ++It)
	{
		AAshfallCharacter* Candidate = *It;
		const float DistSq = FVector::DistSquared(Candidate->GetActorLocation(), Body->GetActorLocation());
		if (DistSq < BestDistSq && IsValidTarget(Candidate) && LineOfSightTo(Candidate, Eyes))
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
	ReceiveAlert(Stimulus.StimulusLocation);
}

void AAshfallZombieController::ReceiveAlert(const FVector& Where)
{
	const AAshfallZombieCharacter* Zombie = GetZombie();
	// a chase or a swing is not interrupted; everything else goes to look
	if (!Zombie || !Definition || Zombie->IsZombieDead() || Zombie->IsAsleep() || Zombie->GetZombieState() == EAshfallZombieState::Stagger
		|| CurrentState == EAshfallZombieState::Chase || CurrentState == EAshfallZombieState::Attack)
	{
		return;
	}
	StartInvestigate(Where);
}

void AAshfallZombieController::HandleDamaged(const FAshfallDamageInfo& Info)
{
	if (AAshfallZombieCharacter* Body = GetZombie(); Body && Body->IsAsleep())
	{
		Body->SetAsleep(false);   // shot from far away
	}
	if (!GetZombie() || !Definition || CurrentState == EAshfallZombieState::Chase || CurrentState == EAshfallZombieState::Attack)
	{
		return;
	}
	AActor* Attacker = Info.Instigator ? Info.Instigator->GetPawn() : nullptr;
	if (IsValidTarget(Attacker))
	{
		StartChase(Attacker);   // being hurt tells it where to go, seen or not
	}
}

// ---------------------------------------------------------------- attack and group

bool AAshfallZombieController::IsInReach(const AActor* Victim, float RangeCm, float HalfAngleDeg) const
{
	const APawn* Body = GetPawn();
	if (!Body || !Victim)
	{
		return false;
	}
	const FVector Delta = Victim->GetActorLocation() - Body->GetActorLocation();
	if (Delta.SizeSquared2D() > FMath::Square(RangeCm) || FMath::Abs(Delta.Z) > AttackHeightCm)
	{
		return false;
	}
	const float Cos = FMath::Cos(FMath::DegreesToRadians(HalfAngleDeg));
	return FVector::DotProduct(Body->GetActorForwardVector().GetSafeNormal2D(), Delta.GetSafeNormal2D()) >= Cos - KINDA_SMALL_NUMBER
		&& LineOfSightTo(Victim, Body->GetActorLocation() + FVector(0.f, 0.f, EyeHeightCm));
}

void AAshfallZombieController::FaceTarget(const AActor* Victim, float TurnRateDeg)
{
	AAshfallZombieCharacter* Zombie = GetZombie();
	if (!Zombie || !Victim)
	{
		return;
	}
	UCharacterMovementComponent* Movement = Zombie->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = true;
	Movement->RotationRate.Yaw = TurnRateDeg;
	SetControlRotation(FRotator(0.f, (Victim->GetActorLocation() - Zombie->GetActorLocation()).Rotation().Yaw, 0.f));
}

void AAshfallZombieController::StopFacing()
{
	if (AAshfallZombieCharacter* Zombie = GetZombie())
	{
		UCharacterMovementComponent* Movement = Zombie->GetCharacterMovement();
		Movement->bUseControllerDesiredRotation = false;
		Movement->bOrientRotationToMovement = true;
		Movement->RotationRate.Yaw = NormalTurnRate;
	}
}

void AAshfallZombieController::StartAttack()
{
	AAshfallZombieCharacter* Zombie = GetZombie();
	AActor* Victim = Target.Get();
	if (!Zombie || !Victim)
	{
		return;
	}
	EnterState(EAshfallZombieState::Attack);
	StopMovement();
	FaceTarget(Victim, Definition->AttackTurnRateDeg);
	bSwinging = true;
	Zombie->PlayAttack();
	AshfallNoise::Report(this, Zombie->GetActorLocation(), AshfallNoise::Melee(), Zombie);
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AAshfallZombieController::ResolveAttack, Definition->AttackWindupSeconds, false);
}

void AAshfallZombieController::ResolveAttack()
{
	bSwinging = false;
	AAshfallZombieCharacter* Zombie = GetZombie();
	if (!Zombie || Zombie->IsZombieDead())
	{
		return;
	}
	// committed: no more turning until the recovery is over
	SetControlRotation(FRotator(0.f, Zombie->GetActorRotation().Yaw, 0.f));
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AAshfallZombieController::EndAttack,
		FMath::Max(Definition->AttackRecoverSeconds, 0.05f), false);

	AActor* Victim = Target.Get();
	if (!IsValidTarget(Victim) || !IsInReach(Victim, Definition->AttackHitRangeCm, Definition->AttackHalfAngleDeg))
	{
		UE_LOG(LogAshfall, Log, TEXT("Zombie attack: '%s' missed."), *Zombie->GetName());
		return;
	}
	const FVector Chest = Victim->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector Direction = (Victim->GetActorLocation() - Zombie->GetActorLocation()).GetSafeNormal();
	const ACharacter* Hurt = Cast<ACharacter>(Victim);
	FHitResult Hit(Victim, Hurt ? Hurt->GetMesh() : nullptr, Chest, -Direction);
	Hit.BoneName = FName(TEXT("spine_03"));
	UE_LOG(LogAshfall, Log, TEXT("Zombie attack: '%s' hit '%s' for %.0f at %.0f cm."), *Zombie->GetName(), *Victim->GetName(),
		Definition->AttackDamage, FVector::Dist2D(Victim->GetActorLocation(), Zombie->GetActorLocation()));
	UGameplayStatics::ApplyPointDamage(Victim, Definition->AttackDamage, Direction, Hit, this, Zombie, UDamageType::StaticClass());
}

void AAshfallZombieController::EndAttack()
{
	const double Now = GetWorld()->GetTimeSeconds();
	NextAttackTime = Now + Definition->AttackPauseSeconds;
	LastSeenTime = Now;
	StopFacing();
	EnterState(EAshfallZombieState::Chase);
}

void AAshfallZombieController::CancelAttack()
{
	GetWorldTimerManager().ClearTimer(AttackTimer);
	bSwinging = false;
	StopFacing();
}

void AAshfallZombieController::HandleStagger(float Seconds)
{
	if (!GetWorld() || !Definition)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (CurrentState == EAshfallZombieState::Attack)
	{
		CurrentState = EAshfallZombieState::Chase;   // the body shows Stagger; the next think after it hands this over
		LastSeenTime = Now + Seconds;
	}
	CancelAttack();
	StopMovement();
	bResumeMove = true;
	NextAttackTime = Now + Seconds + Definition->AttackPauseSeconds;
}

void AAshfallZombieController::AlertOthers()
{
	const APawn* Body = GetPawn();
	const UAshfallZombieSubsystem* Zombies = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>();
	if (!Body || !Zombies || !Definition || Definition->AlertRadiusCm <= 0.f)
	{
		return;
	}
	for (const TWeakObjectPtr<AAshfallZombieCharacter>& Entry : Zombies->GetZombies())
	{
		AAshfallZombieCharacter* Other = Entry.Get();
		if (!Other || Other == Body || Other->IsZombieDead()
			|| FVector::DistSquared(Other->GetActorLocation(), Body->GetActorLocation()) > FMath::Square(Definition->AlertRadiusCm))
		{
			continue;
		}
		if (AAshfallZombieController* Brain = Cast<AAshfallZombieController>(Other->GetController()))
		{
			const FVector2D Scatter = FMath::RandPointInCircle(AlertScatterCm);
			Brain->ReceiveAlert(Interest + FVector(Scatter.X, Scatter.Y, 0.f));
		}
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
	if (bResumeMove)
	{
		bResumeMove = false;
		if (CurrentState == EAshfallZombieState::Investigate || CurrentState == EAshfallZombieState::Search)
		{
			GoTo(Interest, 80.f);
		}
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (CurrentState == EAshfallZombieState::Attack)
	{
		if (bSwinging && IsValidTarget(Target.Get()))
		{
			FaceTarget(Target.Get(), Definition->AttackTurnRateDeg);   // turns after the victim while the arms go up
		}
#if !UE_BUILD_SHIPPING
		DrawDebug(Now);
#endif
		return;
	}

	// seeing a player starts the chase whatever the zombie was doing
	if (AActor* Seen = FindVisiblePlayer())
	{
		const AActor* Current = Target.Get();
		if (CurrentState != EAshfallZombieState::Chase || !IsValidTarget(Current))
		{
			StartChase(Seen);
		}
		else if (Seen != Current && FVector::Dist(Seen->GetActorLocation(), Zombie->GetActorLocation()) + SwitchTargetAdvantageCm
			< FVector::Dist(Current->GetActorLocation(), Zombie->GetActorLocation()))
		{
			StartChase(Seen);   // somebody clearly closer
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
#if !UE_BUILD_SHIPPING
	if (CVarZombieDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogAshfall, Display, TEXT("Zombie AI: '%s' -> %s"), *GetNameSafe(GetPawn()),
			*StaticEnum<EAshfallZombieState>()->GetNameStringByValue(static_cast<int64>(NewState)));
	}
#endif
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
	if (CurrentState != EAshfallZombieState::Chase && CurrentState != EAshfallZombieState::Attack)
	{
		NextAlertTime = GetWorld()->GetTimeSeconds() + Definition->AlertDelaySeconds;
	}
	Target = NewTarget;
	Interest = NewTarget->GetActorLocation();
	LastSeenTime = GetWorld()->GetTimeSeconds();
	StopFacing();
	EnterState(EAshfallZombieState::Chase);
	GetPathFollowingComponent()->AbortMove(*this, FPathFollowingResultFlags::NewRequest);
}

void AAshfallZombieController::StartInvestigate(const FVector& Where)
{
	Interest = Where;
	StopFacing();
	EnterState(EAshfallZombieState::Investigate);
	GoTo(Where, 80.f);
}

void AAshfallZombieController::StartSearch(const FVector& Where)
{
	Interest = Where;
	Target.Reset();
	StopFacing();
	EnterState(EAshfallZombieState::Search);
	GoTo(Where, 80.f);
}

void AAshfallZombieController::StartWander()
{
	Target.Reset();
	StopFacing();
	EnterState(EAshfallZombieState::Idle);
	StopMovement();
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(Definition->WanderPauseSeconds.X, Definition->WanderPauseSeconds.Y);
}

void AAshfallZombieController::ThinkChase(double Now)
{
	AActor* Current = Target.Get();
	if (!IsValidTarget(Current))
	{
		// the victim died or went down: leave it and turn to the next one, else back to normal
		if (AActor* Next = FindNearbyPlayer())
		{
			StartChase(Next);
		}
		else
		{
			StartWander();
		}
		return;
	}
	const bool bSeen = CanSee(Current);
	if (bSeen)
	{
		LastSeenTime = Now;
		Interest = Current->GetActorLocation();   // updated only while the target is in view
	}
	if (Now >= NextAlertTime)
	{
		NextAlertTime = Now + Definition->AlertIntervalSeconds;
		AlertOthers();
	}
	if (Now - LastSeenTime > Definition->LoseTargetSeconds)
	{
		StartSearch(Interest);   // lost it: look where it was last seen
		return;
	}
	if (bSeen && IsInReach(Current, Definition->AttackRangeCm, 180.f))
	{
		// close enough: stand, turn to it, swing when ready
		StopMovement();
		FaceTarget(Current, NormalTurnRate);
		if (Now >= NextAttackTime && IsInReach(Current, Definition->AttackRangeCm, AttackStartHalfAngleDeg))
		{
			StartAttack();
		}
		return;
	}
	StopFacing();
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
	if (CurrentState == EAshfallZombieState::Chase || CurrentState == EAshfallZombieState::Attack
		|| CurrentState == EAshfallZombieState::Investigate || CurrentState == EAshfallZombieState::Search)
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

// Ashfall.DebugZombiePlace <Index> <X> <Y> <Yaw> [DelaySeconds]: puts one zombie somewhere (server console), to set up sight, alert
// and search tests without input. The index counts the zombies in the level.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugZombiePlace(
	TEXT("Ashfall.DebugZombiePlace"), TEXT("Ashfall.DebugZombiePlace <Index> <X> <Y> <Yaw> [DelaySeconds]: move one zombie (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 4)
		{
			return;
		}
		const int32 Index = FCString::Atoi(*Args[0]);
		const float X = FCString::Atof(*Args[1]);
		const float Y = FCString::Atof(*Args[2]);
		const float Yaw = FCString::Atof(*Args[3]);
		const float Delay = Args.Num() > 4 ? FCString::Atof(*Args[4]) : 0.f;
		TWeakObjectPtr<UWorld> Weak(World);
		const auto Place = [Weak, Index, X, Y, Yaw]()
		{
			if (!Weak.IsValid())
			{
				return;
			}
			int32 Count = 0;
			for (TActorIterator<AAshfallZombieCharacter> It(Weak.Get()); It; ++It, ++Count)
			{
				if (Count == Index)
				{
					It->TeleportTo(FVector(X, Y, It->GetActorLocation().Z), FRotator(0.f, Yaw, 0.f));
					UE_LOG(LogAshfall, Display, TEXT("DebugZombiePlace: %s to %s"), *It->GetName(), *It->GetActorLocation().ToString());
					return;
				}
			}
		};
		if (Delay <= 0.f)
		{
			Place();
			return;
		}
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(Place), Delay, false);
	}));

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
