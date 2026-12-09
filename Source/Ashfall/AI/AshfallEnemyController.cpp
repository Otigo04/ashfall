// Senses, events, shooting and the debug snapshot. Combat is in AshfallEnemyTactics.cpp, calm life in AshfallEnemyRoutine.cpp.
#include "AI/AshfallEnemyController.h"
#include "AI/AshfallEnemyCharacter.h"
#include "AI/AshfallEnemyDefinition.h"
#include "AI/AshfallSquadSubsystem.h"

#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Components/CapsuleComponent.h"
#include "Combat/AshfallBodyLanguageComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIAI, Log, All);

AAshfallEnemyController::AAshfallEnemyController()
{
	PrimaryActorTick.bCanEverTick = true;

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("Sight"));
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;   // teams are decided by the health component
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	SightConfig->SetMaxAge(4.f);
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("Hearing"));
	HearingConfig->DetectionByAffiliation = SightConfig->DetectionByAffiliation;

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	Perception->ConfigureSense(*SightConfig);
	Perception->ConfigureSense(*HearingConfig);
	Perception->SetDominantSense(UAISenseConfig_Sight::StaticClass());
	SetPerceptionComponent(*Perception);
}

void AAshfallEnemyController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Body = Cast<ACharacter>(InPawn);
	const AAshfallEnemyCharacter* Enemy = Cast<AAshfallEnemyCharacter>(InPawn);
	Definition = Enemy ? Enemy->Definition.Get() : nullptr;
	if (!Definition)
	{
		Definition = NewObject<UAshfallEnemyDefinition>(this);   // default values
	}
	Health = InPawn->FindComponentByClass<UAshfallHealthComponent>();
	Weapon = InPawn->FindComponentByClass<UAshfallWeaponComponent>();
	Voice = InPawn->FindComponentByClass<UAshfallBarkComponent>();
	Language = InPawn->FindComponentByClass<UAshfallBodyLanguageComponent>();
	Squad = GetWorld()->GetSubsystem<UAshfallSquadSubsystem>();
	Home = InPawn->GetActorLocation();
	ChatCooldown = FMath::FRandRange(4.f, 14.f);
	if (Health)
	{
		Health->OnDamaged.AddUniqueDynamic(this, &AAshfallEnemyController::HandleDamaged);
		Health->OnDeath.AddUniqueDynamic(this, &AAshfallEnemyController::HandleDeath);
	}

	SightConfig->SightRadius = Definition->SightRange;
	SightConfig->LoseSightRadius = Definition->SightRange * 1.2f;
	SightConfig->PeripheralVisionAngleDegrees = Definition->SightHalfAngle;
	HearingConfig->HearingRange = Definition->HearingRange;
	GetPerceptionComponent()->ConfigureSense(*SightConfig);
	GetPerceptionComponent()->ConfigureSense(*HearingConfig);
	GetPerceptionComponent()->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AAshfallEnemyController::HandlePerception);
}

// ---------------------------------------------------------------------------------------------- helpers
bool AAshfallEnemyController::IsHostile(const AActor* Actor) const
{
	const UAshfallHealthComponent* Other = Actor ? Actor->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	return Other && Health && Other->Team != Health->Team && !Other->IsDead();
}

bool AAshfallEnemyController::IsFighting() const
{
	return State == EAshfallEnemyState::TakeCover || State == EAshfallEnemyState::Hide || State == EAshfallEnemyState::Peek
		|| State == EAshfallEnemyState::Fight || State == EAshfallEnemyState::Push || State == EAshfallEnemyState::Flank
		|| State == EAshfallEnemyState::Suppress;
}

FVector AAshfallEnemyController::Feet() const
{
	return Body->GetActorLocation() - FVector(0.f, 0.f, Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

bool AAshfallEnemyController::Clear(const FVector& From, const FVector& To) const
{
	return BlockedAt(From, To) < 0.f;
}

float AAshfallEnemyController::BlockedAt(const FVector& From, const FVector& To) const
{
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	// precise geometry, like the bullets: a railing is not a wall
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallEnemySight), true, Body);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Objects, Params) ? Hit.Distance : -1.f;
}

void AAshfallEnemyController::ForEachAlly(float Radius, TFunctionRef<void(AController*, APawn*)> Visit) const
{
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		AController* Other = It->GetController();
		if (Other && Other != this && Other->Implements<UAshfallAlertableInterface>()
			&& UAshfallHealthComponent::AreAllies(Body, *It) && UAshfallHealthComponent::IsAliveActor(*It)
			&& FVector::Dist(It->GetActorLocation(), Body->GetActorLocation()) < Radius)
		{
			Visit(Other, *It);
		}
	}
}

bool AAshfallEnemyController::FriendInLine(const FVector& To) const
{
	const FVector Eyes = Body->GetPawnViewLocation();
	bool bBlocked = false;
	ForEachAlly(2500.f, [&](AController*, APawn* Ally)
	{
		const FVector Middle = Ally->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector Closest = FMath::ClosestPointOnSegment(Middle, Eyes, To);
		bBlocked |= FVector::DistSquared(Closest, Middle) < FMath::Square(65.f);
	});
	return bBlocked;
}

bool AAshfallEnemyController::Say(EAshfallBark Bark) const
{
	return Voice && Voice->Say(Bark);
}

void AAshfallEnemyController::Signal(EAshfallGesture Gesture, const FVector& Towards, float Seconds) const
{
	if (Language)
	{
		Language->PlayGesture(Gesture, Towards, Seconds);
	}
}

void AAshfallEnemyController::LookAt(const FVector& Point, float Seconds) const
{
	if (Language)
	{
		Language->LookAtPoint(Point, Seconds);
	}
}

void AAshfallEnemyController::Run(const FVector& Where, float Speed)
{
	Body->GetCharacterMovement()->MaxWalkSpeed = Speed;
	MoveToLocation(Where, 30.f, false, true, true, true);
}

bool AAshfallEnemyController::HasArrived(const FVector& Where, float Radius) const
{
	return FVector::Dist2D(Feet(), Where) < Radius;
}

void AAshfallEnemyController::FaceToward(const FVector& Point, float DeltaTime)
{
	const FRotator Wanted(0.f, (Point - Body->GetActorLocation()).Rotation().Yaw, 0.f);
	Body->SetActorRotation(FMath::RInterpTo(Body->GetActorRotation(), Wanted, DeltaTime, 4.f));
}

void AAshfallEnemyController::SetState(EAshfallEnemyState NewState)
{
	if (State == NewState || State == EAshfallEnemyState::Dead)
	{
		return;
	}
	const EAshfallEnemyState Old = State;
	State = NewState;
	StateTime = 0.f;
	if (Old == EAshfallEnemyState::Flank && Squad)
	{
		Squad->EndFlank(this);
	}
	UE_LOG(LogFIAI, Display, TEXT("[FIAI] %s: %s -> %s"), Body ? *Body->GetName() : TEXT("?"),
		*UEnum::GetDisplayValueAsText(Old).ToString(), *UEnum::GetDisplayValueAsText(NewState).ToString());
	OnStateChanged.Broadcast(Old, NewState);
}

// ---------------------------------------------------------------------------------------------- stimuli
void AAshfallEnemyController::HandlePerception(AActor* Actor, FAIStimulus Stimulus)
{
	if (State == EAshfallEnemyState::Dead || !IsHostile(Actor) || !Stimulus.WasSuccessfullySensed())
	{
		return;
	}
	// seeing is polled in Sense(); events only matter for noises
	if (Stimulus.Type != UAISense::GetSenseID<UAISense_Hearing>())
	{
		return;
	}
	NoiseAt = Stimulus.StimulusLocation;
	NoiseTime = GetWorld()->GetTimeSeconds();
	if (IsFighting())
	{
		if (!bSees && Unseen > 1.f)
		{
			LastKnown = Stimulus.StimulusLocation;   // in a fight a noise tells where to look
		}
		return;
	}
	if (State == EAshfallEnemyState::Search)
	{
		LastKnown = Stimulus.StimulusLocation;
		SearchPoints.Insert(Stimulus.StimulusLocation, 0);
		bWalking = false;
		return;
	}
	if (Reaction >= 0.f)
	{
		return;
	}
	if (State == EAshfallEnemyState::Investigate)
	{
		LastKnown = Stimulus.StimulusLocation;
		bWalking = bCheckedAround = false;
		return;
	}
	StartInvestigate(Stimulus.StimulusLocation, false);
	// one colleague comes along
	AController* Closest = nullptr;
	float Best = 1500.f;
	ForEachAlly(Best, [&](AController* Other, APawn* Ally)
	{
		const float Distance = FVector::Dist(Ally->GetActorLocation(), Body->GetActorLocation());
		if (Distance < Best)
		{
			Best = Distance;
			Closest = Other;
		}
	});
	if (Closest)
	{
		IAshfallAlertableInterface::Execute_InvestigateNoise(Closest, Stimulus.StimulusLocation);
	}
}

void AAshfallEnemyController::HandleDamaged(const FAshfallDamageInfo& Info)
{
	AActor* Attacker = Info.Instigator ? Info.Instigator->GetPawn() : nullptr;
	if (State == EAshfallEnemyState::Dead || !IsHostile(Attacker) || (Health && Health->IsDead()))
	{
		return;
	}
	Suppression = FMath::Min(1.f, Suppression + 0.35f);
	SeenTime *= 0.7f;   // a hit throws the aim off
	if (!IsFighting() || !Target)
	{
		Engage(Attacker, Attacker->GetActorLocation(), true);
		Say(EAshfallBark::Hit);
		return;
	}
	LastKnown = Attacker->GetActorLocation();
	if (Health && (Health->GetHealthShare() < 0.6f || FMath::FRand() < 0.4f))
	{
		Say(EAshfallBark::Hit);
	}
	// stay put unless the position itself is the problem
	if (State == EAshfallEnemyState::Peek && StateTime > 0.3f && FMath::FRand() < 0.5f)
	{
		PeekLength = StateTime;
	}
	else if (State == EAshfallEnemyState::Hide && bExposed && CoverAge > 1.5f)
	{
		GoToCover(Definition->PreferredDistance, true);
	}
	else if (State == EAshfallEnemyState::Fight && CoverAge > 1.f)
	{
		CoverAge = 0.f;
		GoToCover(Definition->PreferredDistance, false);
	}
}

void AAshfallEnemyController::AlertToThreat_Implementation(AActor* Threat, FVector Location)
{
	if (State == EAshfallEnemyState::Dead || !IsHostile(Threat))
	{
		return;
	}
	if (!IsFighting())
	{
		Engage(Threat, Location, false);
	}
	else if (!bSees && Unseen > 1.f)
	{
		LastKnown = Location;   // an ally can see what we cannot
	}
}

void AAshfallEnemyController::NoticeShotNearby_Implementation(AActor* Shooter, FVector Closest)
{
	if (State == EAshfallEnemyState::Dead || !IsHostile(Shooter))
	{
		return;
	}
	Suppression = FMath::Min(1.f, Suppression + 0.22f);
	if (!IsFighting())
	{
		// a bullet next to the ear leaves no doubt
		Say(EAshfallBark::ShotAt);
		Engage(Shooter, Shooter->GetActorLocation(), true);
	}
	else if (!bSees && Unseen > 1.f)
	{
		LastKnown = Shooter->GetActorLocation() + FVector(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), 0.f);
	}
}

void AAshfallEnemyController::NoticeAllyDown_Implementation(AActor* Killer, FVector Location)
{
	if (State == EAshfallEnemyState::Dead)
	{
		return;
	}
	Suppression = FMath::Min(1.f, Suppression + 0.3f);
	Say(EAshfallBark::ManDown);
	if (!IsFighting() && IsHostile(Killer))
	{
		const FVector Roughly = Killer->GetActorLocation()
			+ FVector(FMath::FRandRange(-300.f, 300.f), FMath::FRandRange(-300.f, 300.f), 0.f);
		Engage(Killer, Roughly, false);
	}
}

void AAshfallEnemyController::CoverAlly_Implementation(float Seconds)
{
	const bool bFree = State == EAshfallEnemyState::Hide || State == EAshfallEnemyState::Peek || State == EAshfallEnemyState::Fight;
	if (!bFree || !Target || Weapon->IsReloading())
	{
		return;
	}
	SetState(EAshfallEnemyState::Suppress);
	SuppressTime = Seconds;
	ShotTimer = FMath::FRandRange(0.1f, 0.25f);
	BurstLeft = 0;
	Say(EAshfallBark::Covering);
}

void AAshfallEnemyController::WarnAllies()
{
	Told.Reset();
	ForEachAlly(AlertRadius, [this](AController* Other, APawn* Ally)
	{
		IAshfallAlertableInterface::Execute_AlertToThreat(Other, Target, LastKnown);
		Told.Add(Ally);
	});
	if (Told.Num())
	{
		ToldAt = GetWorld()->GetTimeSeconds();
		UE_LOG(LogFIAI, Display, TEXT("[FIAI] %s tells %d ally(s)"), *Body->GetName(), Told.Num());
	}
}

void AAshfallEnemyController::Engage(AActor* NewTarget, const FVector& Location, bool bWarnAllies)
{
	EndChat();
	Target = NewTarget;
	LastKnown = Anchor = Location;
	Reaction = -1.f;
	Unseen = 0.f;
	BlindPeeks = PeekDelays = 0;
	EngagedTime = StillTime = SeenTime = 0.f;
	ShareTimer = 3.f;
	Body->UnCrouch();
	if (Language)
	{
		Language->ClearLook();
		Language->StopGesture();
	}
	if (bWarnAllies)
	{
		Say(EAshfallBark::Spotted);
		Signal(EAshfallGesture::Point, Location);
		WarnAllies();
	}
	GoToCover(Definition->PreferredDistance, false);
}

void AAshfallEnemyController::HandleDeath(const FAshfallDamageInfo& Info)
{
	const FVector Here = Body->GetActorLocation();
	AActor* Killer = Info.Instigator ? Info.Instigator->GetPawn() : nullptr;
	SetState(EAshfallEnemyState::Dead);
	bHasCover = false;
	bWantsFire = bTrigger = false;
	ChatTime = -1.f;
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	GetPerceptionComponent()->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
	GetPerceptionComponent()->SetSenseEnabled(UAISense_Hearing::StaticClass(), false);
	SetActorTickEnabled(false);
	if (Squad)
	{
		Squad->EndFlank(this);
	}
	if (Voice)
	{
		Voice->Silence();
	}
	// those close by hear it
	ForEachAlly(1800.f, [Killer, Here](AController* Other, APawn*)
	{
		IAshfallAlertableInterface::Execute_NoticeAllyDown(Other, Killer, Here);
	});
}

// ---------------------------------------------------------------------------------------------- senses
void AAshfallEnemyController::Sense(float DeltaTime)
{
	const float Interval = 0.12f;
	SenseTimer -= DeltaTime;
	Unseen += DeltaTime;
	if (SenseTimer > 0.f)
	{
		return;
	}
	SenseTimer = Interval;

	// calm: has the sight sense got a hostile in view?
	if (IsCalm() && Reaction < 0.f)
	{
		TArray<AActor*> Seen;
		GetPerceptionComponent()->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), Seen);
		for (AActor* Actor : Seen)
		{
			if (IsHostile(Actor))
			{
				Target = Actor;
				LastKnown = Actor->GetActorLocation();
				// far away takes longer to be sure; someone on edge is quicker
				const float Range = FVector::Dist(Actor->GetActorLocation(), Body->GetActorLocation());
				ReactionFull = Definition->ReactionTime * FMath::Lerp(0.6f, 1.6f, FMath::Clamp(Range / 2000.f, 0.f, 1.f))
					* (AlertedTime > 0.f ? 0.5f : 1.f);
				Reaction = ReactionFull;
				break;
			}
		}
	}
	if (!Target)
	{
		bSees = false;
		return;
	}
	const FVector Eyes = Body->GetPawnViewLocation();
	const FVector At = Target->GetActorLocation();
	const bool bInRange = FVector::Dist(Eyes, At) < Definition->SightRange * 1.35f;
	bSees = bInRange && (Clear(Eyes, At + FVector(0.f, 0.f, 20.f)) || Clear(Eyes, At + FVector(0.f, 0.f, 70.f)));
	// can the target look into our hiding place?
	bExposed = bHasCover && Clear(Cover + FVector(0.f, 0.f, ChestCrouched), At + FVector(0.f, 0.f, 62.f));
	if (!bSees)
	{
		SeenTime = FMath::Max(0.f, SeenTime - Interval * 0.35f);   // the aim is not forgotten behind a crate
		return;
	}
	Unseen = 0.f;
	SeenTime = FMath::Min(SeenTime + Interval, Definition->AimSettleTime);
	LastKnown = At;
	TargetVelocity = Target->GetVelocity();
	BlindPeeks = 0;
	if (IsFighting())
	{
		ShareTimer -= Interval;
		if (ShareTimer <= 0.f)
		{
			ShareTimer = 3.f;
			WarnAllies();
		}
	}
}

// ---------------------------------------------------------------------------------------------- shooting
void AAshfallEnemyController::StopShooting()
{
	if (bTrigger)
	{
		Weapon->ReleaseFire();
		bTrigger = false;
	}
	bWantsFire = false;
	BurstLeft = 0;
}

void AAshfallEnemyController::Shoot(float DeltaTime)
{
	const UAshfallWeaponDefinition* Gun = Weapon->GetWeapon();
	if (!Gun)
	{
		return;
	}
	ShotTimer -= DeltaTime;

	// shoot at what is visible, or keep the head of someone down who has just ducked away
	bool bAllowed = bWantsFire && !Weapon->IsReloading();
	if (bAllowed && !bSees)
	{
		const FVector Eyes = Body->GetPawnViewLocation();
		const float Wall = BlockedAt(Eyes, LastKnown + FVector(0.f, 0.f, 30.f));
		const float Patience = State == EAshfallEnemyState::Suppress ? 14.f : 3.f;
		bAllowed = Unseen < Patience && (Wall < 0.f || Wall > 300.f);
	}
	if (bAllowed && FriendInLine(GetFocalPoint()))
	{
		bAllowed = false;   // never through a colleague
	}

	if (bTrigger)
	{
		const int32 Out = AmmoAtPull - Weapon->GetAmmo();
		if (!Gun->bAutomatic || !bAllowed || Out >= BurstLeft || Weapon->GetAmmo() <= 0)
		{
			Weapon->ReleaseFire();
			bTrigger = false;
			if (Gun->bAutomatic)
			{
				BurstLeft = 0;
				ShotTimer = FMath::FRandRange(Definition->BurstPause.X, Definition->BurstPause.Y);
			}
		}
		return;
	}
	if (!bAllowed || ShotTimer > 0.f)
	{
		return;
	}
	if (Weapon->GetAmmo() <= 0)
	{
		Weapon->Reload();
		return;
	}
	// only pull the trigger once the gun actually points there
	const FVector Wanted = (GetFocalPoint() - Body->GetPawnViewLocation()).GetSafeNormal();
	if (FVector::DotProduct(Wanted, GetControlRotation().Vector()) < FMath::Cos(FMath::DegreesToRadians(7.f)))
	{
		return;
	}
	if (BurstLeft <= 0)
	{
		BurstLeft = FMath::RandRange(Definition->BurstShots.X, Definition->BurstShots.Y);
		if (State == EAshfallEnemyState::Suppress)
		{
			BurstLeft += BurstLeft / 2;
		}
	}
	AmmoAtPull = Weapon->GetAmmo();
	Weapon->PressFire();
	bTrigger = true;
	if (!Gun->bAutomatic)
	{
		--BurstLeft;
		ShotTimer = BurstLeft > 0 ? FMath::FRandRange(Definition->ShotInterval.X, Definition->ShotInterval.Y)
			: FMath::FRandRange(Definition->BurstPause.X, Definition->BurstPause.Y);
	}
}

// ---------------------------------------------------------------------------------------------- debug
FAshfallAIDebugInfo AAshfallEnemyController::GetAIDebugInfo_Implementation() const
{
	FAshfallAIDebugInfo Info;
	const float Now = GetWorld()->GetTimeSeconds();
	Info.GoalLabel = TEXT("COVER");
	Info.Cover = Cover;
	Info.bHasCover = bHasCover;
	if (State == EAshfallEnemyState::Dead)
	{
		Info.Awareness = EAshfallAwareness::Dead;
		Info.Action = TEXT("DEAD");
	}
	else if (IsCalm() && Target && Reaction >= 0.f)
	{
		Info.Awareness = EAshfallAwareness::Noticing;
		Info.Action = TEXT("SPOTTING YOU");
		Info.Notice = 1.f - Reaction / FMath::Max(ReactionFull, 0.01f);
	}
	else
	{
		Info.Awareness = EAshfallAwareness::Combat;
		switch (State)
		{
		case EAshfallEnemyState::Patrol:
			Info.Awareness = EAshfallAwareness::Unaware;
			Info.Action = ChatTime >= 0.f ? TEXT("CHATTING") : AlertedTime > 0.f ? TEXT("PATROL (ON EDGE)")
				: LookPause > 0.f ? TEXT("LOOKING AROUND") : TEXT("PATROL");
			break;
		case EAshfallEnemyState::Investigate:
			Info.Awareness = EAshfallAwareness::HeardNoise;
			Info.Action = NoiseDelay > 0.f ? TEXT("WHAT WAS THAT?") : bSupporting ? TEXT("BACKING UP") : TEXT("CHECKING NOISE");
			break;
		case EAshfallEnemyState::Search: Info.Awareness = EAshfallAwareness::Searching; Info.Action = TEXT("SEARCHING YOU"); break;
		case EAshfallEnemyState::TakeCover: Info.Action = bRetreated && Suppression > 0.2f ? TEXT("FALLING BACK") : TEXT("MOVING TO COVER"); break;
		case EAshfallEnemyState::Hide:
			Info.Action = Suppression > 0.7f ? TEXT("PINNED DOWN") : PeekDelays > 0 ? TEXT("WAITING FOR AN OPENING") : TEXT("IN COVER");
			break;
		case EAshfallEnemyState::Peek: Info.Action = TEXT("SHOOTING FROM COVER"); break;
		case EAshfallEnemyState::Push: Info.Action = TEXT("RUSHING YOU"); Info.GoalLabel = TEXT("RUSH TO"); break;
		case EAshfallEnemyState::Flank: Info.Action = TEXT("FLANKING YOU"); Info.GoalLabel = TEXT("FLANK TO"); break;
		case EAshfallEnemyState::Suppress: Info.Action = TEXT("SUPPRESSING"); break;
		default: Info.Action = TEXT("SHOOTING IN THE OPEN"); break;
		}
	}
	if (State == EAshfallEnemyState::Push || State == EAshfallEnemyState::Flank)
	{
		Info.Cover = Goal;
		Info.bHasCover = true;
	}
	Info.Name = Definition ? Definition->DisplayName.ToString() : FString();
	if (Weapon && Weapon->GetWeapon())
	{
		Info.Weapon = Weapon->GetWeapon()->DisplayName.ToString();
		Info.Ammo = Weapon->GetAmmo();
		if (Weapon->IsReloading())
		{
			Info.Action += TEXT("  (RELOAD)");
		}
	}
	Info.bSeesTarget = bSees && Target != nullptr;
	Info.bHasLastKnown = Target != nullptr || State == EAshfallEnemyState::Investigate;
	Info.LastKnown = LastKnown;
	Info.bHasCover = Info.bHasCover && Info.Awareness == EAshfallAwareness::Combat;
	Info.Peek = State == EAshfallEnemyState::Push || State == EAshfallEnemyState::Flank ? Goal : PeekSpot;
	Info.SightRange = Definition ? Definition->SightRange : 0.f;
	Info.SightHalfAngle = Definition ? Definition->SightHalfAngle : 0.f;
	for (const TWeakObjectPtr<AActor>& Ally : Told)
	{
		if (Ally.IsValid())
		{
			Info.Told.Add(Ally.Get());
		}
	}
	Info.ToldAge = Now - ToldAt;
	Info.Noise = NoiseAt;
	Info.NoiseAge = Now - NoiseTime;
	return Info;
}

// ---------------------------------------------------------------------------------------------- tick
void AAshfallEnemyController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Body || !Weapon || State == EAshfallEnemyState::Dead)
	{
		return;
	}
	StateTime += DeltaSeconds;
	Suppression = FMath::Max(0.f, Suppression - 0.3f * DeltaSeconds);
	RushCooldown -= DeltaSeconds;
	AlertedTime -= DeltaSeconds;
	ChatCooldown -= DeltaSeconds;
	DodgeCooldown -= DeltaSeconds;

	if (Target && !IsHostile(Target))
	{
		// the player is down
		Say(EAshfallBark::TargetDown);
		Target = nullptr;
		bSees = bHasCover = bWalking = false;
		Reaction = -1.f;
		Body->UnCrouch();
		StopShooting();
		SetState(EAshfallEnemyState::Patrol);
	}
	Sense(DeltaSeconds);

	if (IsCalm() && Target && Reaction >= 0.f)
	{
		// a moment of surprise: stop and turn towards what was seen
		EndChat();
		StopMovement();
		SetFocalPoint(LastKnown + FVector(0.f, 0.f, 25.f));
		LookAt(LastKnown + FVector(0.f, 0.f, 40.f), 0.5f);
		Weapon->PressAim();
		Reaction -= DeltaSeconds;
		if (Reaction < 0.f)
		{
			Engage(Target, LastKnown, true);
		}
		return;
	}
	if (State == EAshfallEnemyState::Patrol)
	{
		TickPatrol(DeltaSeconds);
	}
	else if (State == EAshfallEnemyState::Investigate)
	{
		TickInvestigate(DeltaSeconds);
	}
	else if (Target)
	{
		TickCombat(DeltaSeconds);
	}
	if (IsCalm())
	{
		LookForCorpses();
	}
}

void AAshfallEnemyController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	const APawn* Me = GetPawn();
	if (!Me)
	{
		return;
	}
	// unlike the default this keeps the pitch, so the arms aim up and down at the target
	FRotator Wanted = Me->GetActorRotation();
	const FVector Focus = GetFocalPoint();
	if (FAISystem::IsValidLocation(Focus))
	{
		Wanted = (Focus - Me->GetPawnViewLocation()).Rotation();
	}
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), Wanted, DeltaTime, 10.f));
}
