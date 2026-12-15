#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieAnimInstance.h"
#include "Zombie/AshfallZombieController.h"
#include "Zombie/AshfallZombieDefinition.h"
#include "Zombie/AshfallZombieSubsystem.h"

#include "Combat/AshfallBloodComponent.h"
#include "Combat/AshfallRagdollComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/AshfallLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AAshfallZombieCharacter::AAshfallZombieCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(
		TEXT("/Game/Ashfall/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	GetMesh()->SetSkeletalMeshAsset(Body.Object);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -89.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetHiddenInGame(true);   // the rigid parts of the definition are what is seen
	GetMesh()->SetAnimInstanceClass(UAshfallZombieAnimInstance::StaticClass());

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 180.f, 0.f);
	Movement->MaxWalkSpeed = 90.f;
	Movement->MaxAcceleration = 600.f;
	Movement->bUseRVOAvoidance = true;
	Movement->AvoidanceConsiderationRadius = 150.f;
	bUseControllerRotationYaw = false;

	Health = CreateDefaultSubobject<UAshfallHealthComponent>(TEXT("Health"));
	Health->Team = 1;
	Ragdoll = CreateDefaultSubobject<UAshfallRagdollComponent>(TEXT("Ragdoll"));
	Blood = CreateDefaultSubobject<UAshfallBloodComponent>(TEXT("Blood"));

	AIControllerClass = AAshfallZombieController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AAshfallZombieCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AAshfallZombieCharacter, Definition, COND_InitialOnly);
	DOREPLIFETIME(AAshfallZombieCharacter, State);
	DOREPLIFETIME(AAshfallZombieCharacter, DeathDirection);
	DOREPLIFETIME(AAshfallZombieCharacter, bDead);
	DOREPLIFETIME(AAshfallZombieCharacter, bAsleep);
	DOREPLIFETIME(AAshfallZombieCharacter, SwingSerial);
	DOREPLIFETIME(AAshfallZombieCharacter, StaggerSerial);
	DOREPLIFETIME(AAshfallZombieCharacter, StaggerSeconds);
}

// ---------------------------------------------------------------- setup

void AAshfallZombieCharacter::BuildBody()
{
	for (UStaticMeshComponent* Part : BodyParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	BodyParts.Reset();
	if (!Definition)
	{
		return;
	}
	for (const FAshfallBodyPart& Entry : Definition->Parts)
	{
		if (!Entry.Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Part->SetStaticMesh(Entry.Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the mannequin physics bodies are the hit shapes
		Part->SetupAttachment(GetMesh(), Entry.Socket);
		if (Definition->BodyMaterial)
		{
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				Part->SetMaterial(Slot, Definition->BodyMaterial);
			}
		}
		Part->RegisterComponent();
		BodyParts.Add(Part);
	}
}

void AAshfallZombieCharacter::ApplyDefinition()
{
	if (!Definition)
	{
		return;
	}
	Health->MaxHealth = Definition->MaxHealth;
	Ragdoll->CorpseLifeSpan = Definition->CorpseLifeSeconds;
	ApplyStateSpeed();
}

void AAshfallZombieCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildBody();   // so the editor shows the zombie
}

void AAshfallZombieCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (BodyParts.IsEmpty())
	{
		BuildBody();   // placed actors do not run the construction script again when the game loads them
	}
	ApplyDefinition();
}

void AAshfallZombieCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Health->OnDeath.AddDynamic(this, &AAshfallZombieCharacter::HandleDeath);
		if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>())
		{
			Subsystem->Register(this);
		}
	}
	ApplySleep();   // a late joiner can get a sleeping zombie
	if (bDead)
	{
		BeginDeadVisuals();   // joined late and the zombie is already down
	}
}

void AAshfallZombieCharacter::OnRep_Definition()
{
	BuildBody();
	ApplyDefinition();
}

void AAshfallZombieCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>())
	{
		Subsystem->Unregister(this);
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- spawn and sleep

bool AAshfallZombieCharacter::Spawn(UWorld* World, UAshfallZombieDefinition* InDefinition, const FVector& Floor, float Yaw,
	TArray<TWeakObjectPtr<AAshfallZombieCharacter>>& Into)
{
	if (!World || !InDefinition || World->GetNetMode() == NM_Client)
	{
		return false;
	}
	const float HalfHeight = GetDefault<AAshfallZombieCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FTransform Where(FRotator(0.f, Yaw, 0.f), Floor + FVector(0.f, 0.f, HalfHeight + 2.f));
	AAshfallZombieCharacter* Zombie = World->SpawnActorDeferred<AAshfallZombieCharacter>(StaticClass(), Where, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
	if (!Zombie)
	{
		return false;
	}
	Zombie->Definition = InDefinition;   // before the components initialise: the body and the brain read it
	Zombie->FinishSpawning(Where);
	if (!IsValid(Zombie))
	{
		return false;
	}
	Into.Add(Zombie);
	return true;
}

FVector AAshfallZombieCharacter::GetFloorPoint() const
{
	return GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void AAshfallZombieCharacter::SetAsleep(bool bNewAsleep)
{
	if (!HasAuthority() || bDead || bAsleep == bNewAsleep)
	{
		return;
	}
	AAshfallZombieController* Brain = Cast<AAshfallZombieController>(GetController());
	if (bNewAsleep)
	{
		GetWorldTimerManager().ClearTimer(StaggerTimer);
		if (Brain)
		{
			Brain->SetAsleep(true);
		}
		State = EAshfallZombieState::Idle;
		bAsleep = true;
		ApplySleep();
		SetNetDormancy(DORM_DormantAll);   // the last state still goes out first
	}
	else
	{
		SetNetDormancy(DORM_Awake);
		bAsleep = false;
		ApplySleep();
		if (Brain)
		{
			Brain->SetAsleep(false);
		}
	}
}

void AAshfallZombieCharacter::ApplySleep()
{
	if (bDead)
	{
		return;
	}
	if (bAsleep)
	{
		GetCharacterMovement()->StopMovementImmediately();
	}
	SetActorTickEnabled(!bAsleep);
	GetCharacterMovement()->SetComponentTickEnabled(!bAsleep);
	GetMesh()->SetComponentTickEnabled(!bAsleep);
}

void AAshfallZombieCharacter::OnRep_Asleep()
{
	ApplySleep();
}

// ---------------------------------------------------------------- state

void AAshfallZombieCharacter::ApplyStateSpeed()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || !Definition)
	{
		return;
	}
	switch (State)
	{
	case EAshfallZombieState::Chase:
	case EAshfallZombieState::Attack:
		Movement->MaxWalkSpeed = Definition->ChaseSpeed;
		break;
	case EAshfallZombieState::Investigate:
	case EAshfallZombieState::Search:
		Movement->MaxWalkSpeed = Definition->InvestigateSpeed;
		break;
	default:
		Movement->MaxWalkSpeed = Definition->WalkSpeed;
		break;
	}
}

void AAshfallZombieCharacter::SetZombieState(EAshfallZombieState NewState)
{
	if (!HasAuthority() || bDead || State == NewState)
	{
		return;
	}
	// a staggered zombie stays staggered until the timer ends it
	if (State == EAshfallZombieState::Stagger && GetWorldTimerManager().IsTimerActive(StaggerTimer))
	{
		return;
	}
	State = NewState;
	ApplyStateSpeed();
}

void AAshfallZombieCharacter::OnRep_State()
{
	ApplyStateSpeed();
}

void AAshfallZombieCharacter::ApplyStagger_Implementation(float Seconds, FVector FromDirection, AActor* Attacker)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < StaggerImmuneUntil)
	{
		return;   // just got its balance back (the hit still hurts and pushes)
	}
	const float Resistance = Definition ? Definition->StaggerResistance : 0.f;
	const float Duration = Seconds * (1.f - Resistance);
	if (Duration <= 0.f)
	{
		return;
	}
	State = EAshfallZombieState::Stagger;
	StaggerSeconds = Duration;
	++StaggerSerial;
	OnRep_Stagger();   // the server (listen host) shows it too
	StaggerImmuneUntil = Now + Duration + (Definition ? Definition->StaggerImmunitySeconds : 0.f);
	// walking stays enabled: the knockback of the hit still moves it, the brain just stops steering
	GetCharacterMovement()->StopMovementImmediately();
	if (AAshfallZombieController* Brain = Cast<AAshfallZombieController>(GetController()))
	{
		Brain->HandleStagger(Duration);
	}
	GetWorldTimerManager().SetTimer(StaggerTimer, this, &AAshfallZombieCharacter::EndStagger, Duration, false);
}

void AAshfallZombieCharacter::EndStagger()
{
	if (bDead)
	{
		return;
	}
	State = EAshfallZombieState::Idle;   // the AI picks its state again on its next think
	ApplyStateSpeed();
}

// ---------------------------------------------------------------- attack and stagger on every machine

void AAshfallZombieCharacter::PlayAttack()
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	++SwingSerial;
	OnRep_Swing();
}

void AAshfallZombieCharacter::OnRep_Swing()
{
	// a late joiner gets the counter with the initial data: nothing to show then
	if (HasActorBegunPlay())
	{
		SwingStartTime = GetWorld()->GetTimeSeconds();
		StaggerStartTime = -1.0;
	}
}

void AAshfallZombieCharacter::OnRep_Stagger()
{
	if (HasActorBegunPlay())
	{
		StaggerStartTime = GetWorld()->GetTimeSeconds();
		SwingStartTime = -1.0;   // the swing is lost
	}
}

float AAshfallZombieCharacter::GetSwingAge() const
{
	return SwingStartTime < 0.0 || bDead ? -1.f : static_cast<float>(GetWorld()->GetTimeSeconds() - SwingStartTime);
}

float AAshfallZombieCharacter::GetStaggerAge() const
{
	return StaggerStartTime < 0.0 || bDead ? -1.f : static_cast<float>(GetWorld()->GetTimeSeconds() - StaggerStartTime);
}

float AAshfallZombieCharacter::GetAttackWindup() const
{
	return Definition ? Definition->AttackWindupSeconds : 0.7f;
}

float AAshfallZombieCharacter::GetAttackRecover() const
{
	return Definition ? Definition->AttackRecoverSeconds : 1.f;
}

// ---------------------------------------------------------------- death

void AAshfallZombieCharacter::HandleDeath(const FAshfallDamageInfo& Info)
{
	GetWorldTimerManager().ClearTimer(StaggerTimer);
	if (bAsleep)
	{
		SetNetDormancy(DORM_Awake);
		bAsleep = false;
		ApplySleep();   // the corpse has to fall
	}
	DeathDirection = Info.Direction.GetSafeNormal().IsNearlyZero() ? FVector(0.f, 0.f, 1.f) : Info.Direction.GetSafeNormal();
	State = EAshfallZombieState::Dead;
	bDead = true;
	bRagdolling = true;   // the ragdoll component already reacted to the same death event on the server
	if (AController* Brain = GetController())
	{
		Brain->UnPossess();
	}
}

void AAshfallZombieCharacter::OnRep_Dead()
{
	if (bDead)
	{
		BeginDeadVisuals();
	}
}

void AAshfallZombieCharacter::BeginDeadVisuals()
{
	if (bRagdolling)
	{
		return;
	}
	bRagdolling = true;
	GetMesh()->SetComponentTickEnabled(true);   // in case it died right out of its sleep
	FAshfallDamageInfo Info;
	Info.Direction = DeathDirection;
	Ragdoll->StartRagdoll(Info);   // clients never see the health event, only this replicated flag
}

// ---------------------------------------------------------------- debug

#if !UE_BUILD_SHIPPING
// Ashfall.DebugZombieDamage <Amount> [Head|Body] [DelaySeconds]: hurts every zombie (server console). With a delay the
// damage comes later, so a test can start it on the command line (-ExecCmds) and watch without typing.
static void DoZombieDamage(UWorld* World, float Amount, bool bHead)
{
	for (TActorIterator<AAshfallZombieCharacter> It(World); It; ++It)
	{
		AAshfallZombieCharacter* Zombie = *It;
		FHitResult Hit;
		Hit.BoneName = bHead ? FName(TEXT("head")) : FName(TEXT("spine_03"));
		Hit.Location = Hit.ImpactPoint = Zombie->GetActorLocation() + FVector(0.f, 0.f, bHead ? 70.f : 30.f);
		UGameplayStatics::ApplyPointDamage(Zombie, Amount, Zombie->GetActorForwardVector(), Hit, nullptr, nullptr, UDamageType::StaticClass());
		UE_LOG(LogAshfall, Display, TEXT("DebugZombieDamage: %s took %.0f (%s), dead=%d"), *Zombie->GetName(), Amount,
			bHead ? TEXT("head") : TEXT("body"), Zombie->IsZombieDead());
	}
}

// Ashfall.DebugZombieStagger <Seconds> [DelaySeconds]: staggers every zombie (server console).
static FAutoConsoleCommandWithWorldAndArgs CmdDebugZombieStagger(
	TEXT("Ashfall.DebugZombieStagger"), TEXT("Ashfall.DebugZombieStagger <Seconds> [DelaySeconds]: stagger every zombie (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		const float Seconds = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1.f;
		const float Delay = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		TWeakObjectPtr<UWorld> Weak(World);
		const auto Stagger = [Weak, Seconds]()
		{
			if (!Weak.IsValid())
			{
				return;
			}
			for (TActorIterator<AAshfallZombieCharacter> It(Weak.Get()); It; ++It)
			{
				IAshfallStaggerInterface::Execute_ApplyStagger(*It, Seconds, It->GetActorForwardVector() * -1.f, nullptr);
				UE_LOG(LogAshfall, Display, TEXT("DebugZombieStagger: %s for %.1f s"), *It->GetName(), Seconds);
			}
		};
		if (Delay <= 0.f)
		{
			Stagger();
			return;
		}
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(Stagger), Delay, false);
	}));

// Ashfall.DebugSpawnZombies <Count> [DistanceCm]: a crowd in front of the first player, the same kind as the placed ones (load test).
static FAutoConsoleCommandWithWorldAndArgs CmdDebugSpawnZombies(
	TEXT("Ashfall.DebugSpawnZombies"), TEXT("Ashfall.DebugSpawnZombies <Count> [DistanceCm]: spawn zombies in front of a player (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		const TArray<APawn*> Players = UAshfallZombieSubsystem::PlayerBodies(World);
		TActorIterator<AAshfallZombieCharacter> First(World);
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (Players.IsEmpty() || !First || !First->Definition || !Navigation)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugSpawnZombies: needs a player, a zombie in the level (for its kind) and a navmesh."));
			return;
		}
		UAshfallZombieDefinition* Kind = First->Definition;
		const int32 Count = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 10;
		const float Distance = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 2500.f;
		const FVector Centre = Players[0]->GetActorLocation() + Players[0]->GetActorForwardVector() * Distance;
		TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Spawned;
		for (int32 Try = 0; Try < Count * 6 && Spawned.Num() < Count; ++Try)
		{
			FNavLocation Spot;
			if (Navigation->GetRandomReachablePointInRadius(Centre, 900.f, Spot))
			{
				AAshfallZombieCharacter::Spawn(World, Kind, Spot.Location, FMath::FRandRange(-180.f, 180.f), Spawned);
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugSpawnZombies: %d of %d"), Spawned.Num(), Count);
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugZombieDamage(
	TEXT("Ashfall.DebugZombieDamage"), TEXT("Ashfall.DebugZombieDamage <Amount> [Head|Body] [DelaySeconds]: damage to every zombie (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		const float Amount = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 50.f;
		const bool bHead = Args.Num() > 1 && Args[1].Equals(TEXT("Head"), ESearchCase::IgnoreCase);
		const float Delay = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.f;
		if (Delay <= 0.f)
		{
			DoZombieDamage(World, Amount, bHead);
			return;
		}
		TWeakObjectPtr<UWorld> WeakWorld(World);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, Amount, bHead]()
		{
			if (WeakWorld.IsValid())
			{
				DoZombieDamage(WeakWorld.Get(), Amount, bHead);
			}
		}), Delay, false);
	}));
#endif
