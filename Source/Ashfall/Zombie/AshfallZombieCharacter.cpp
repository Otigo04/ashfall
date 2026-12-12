#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieController.h"
#include "Zombie/AshfallZombieDefinition.h"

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
	// walk/run blend space driven by the speed of the pawn (same animation blueprint as the other characters)
	static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(
		TEXT("/Game/Ashfall/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	if (Anim.Succeeded())
	{
		GetMesh()->SetAnimInstanceClass(Anim.Class);
	}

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
	}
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
	const float Resistance = Definition ? Definition->StaggerResistance : 0.f;
	const float Duration = Seconds * (1.f - Resistance);
	if (Duration <= 0.f)
	{
		return;
	}
	State = EAshfallZombieState::Stagger;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetWorldTimerManager().SetTimer(StaggerTimer, this, &AAshfallZombieCharacter::EndStagger, Duration, false);
}

void AAshfallZombieCharacter::EndStagger()
{
	if (bDead)
	{
		return;
	}
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	State = EAshfallZombieState::Idle;   // the AI picks its state again on its next think
	ApplyStateSpeed();
}

// ---------------------------------------------------------------- death

void AAshfallZombieCharacter::HandleDeath(const FAshfallDamageInfo& Info)
{
	GetWorldTimerManager().ClearTimer(StaggerTimer);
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
