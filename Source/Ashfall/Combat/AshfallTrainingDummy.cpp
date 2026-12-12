#include "Combat/AshfallTrainingDummy.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Player/AshfallCharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"

namespace
{
	constexpr float SwingAnimSeconds = 0.9f;
	constexpr float ThinkIntervalSeconds = 0.2f;
	constexpr float CapsuleRadius = 40.f;
	constexpr float CapsuleHalfHeight = 90.f;
}

AAshfallTrainingDummy::AAshfallTrainingDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;   // only while the swing animation runs
	bReplicates = true;
	SetReplicatingMovement(true);   // the server turns it towards its victim
	SetCanBeDamaged(true);

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Capsule->SetCollisionObjectType(ECC_Pawn);
	Capsule->SetCollisionResponseToAllChannels(ECR_Block);   // bullets (visibility trace), melee sweep and bodies
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Ignore);
	SetRootComponent(Capsule);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	auto MakeMesh = [this](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& Location, const FVector& Scale)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(Mesh);
		Component->SetRelativeLocation(Location);
		Component->SetRelativeScale3D(Scale);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the capsule is the hit shape
		Component->SetGenerateOverlapEvents(false);
		return Component;
	};
	// feet at the bottom of the capsule
	Torso = MakeMesh(TEXT("Torso"), Cylinder.Object, Capsule, FVector(0.f, 0.f, -10.f), FVector(0.7f, 0.7f, 1.4f));
	Head = MakeMesh(TEXT("Head"), Sphere.Object, Capsule, FVector(0.f, 0.f, 78.f), FVector(0.3f, 0.3f, 0.3f));

	ArmPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ArmPivot"));
	ArmPivot->SetupAttachment(Capsule);
	ArmPivot->SetRelativeLocation(FVector(10.f, 0.f, 45.f));   // shoulder, in front of the chest
	Arm = MakeMesh(TEXT("Arm"), Cube.Object, ArmPivot, FVector(55.f, 0.f, 0.f), FVector(1.1f, 0.18f, 0.18f));

	Health = CreateDefaultSubobject<UAshfallHealthComponent>(TEXT("Health"));
	Health->MaxHealth = 150.f;
	Health->Team = 1;   // hostile: players hurt it, it does not hurt its own team
}

void AAshfallTrainingDummy::BeginPlay()
{
	Super::BeginPlay();

	auto Paint = [](UStaticMeshComponent* Component, const TCHAR* Path)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn))
		{
			Component->SetMaterial(0, Material);
		}
	};
	Paint(Torso, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_Steel.MI_Target_Steel"));
	Paint(Head, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_White.MI_Target_White"));
	Paint(Arm, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_Red.MI_Target_Red"));

	if (HasAuthority())
	{
		if (Health)
		{
			Health->OnDeath.AddDynamic(this, &AAshfallTrainingDummy::HandleDeath);
		}
		GetWorldTimerManager().SetTimer(ThinkTimer, this, &AAshfallTrainingDummy::Think, ThinkIntervalSeconds, true);
	}
	ShowDeadState(bDead);
}

void AAshfallTrainingDummy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallTrainingDummy, bDead);
	DOREPLIFETIME(AAshfallTrainingDummy, SwingSerial);
}

// ---------------------------------------------------------------- server logic

AActor* AAshfallTrainingDummy::FindVictim() const
{
	AActor* Best = nullptr;
	float BestDistSq = FMath::Square(AttackRangeCm);
	for (TActorIterator<AAshfallCharacter> It(GetWorld()); It; ++It)
	{
		AAshfallCharacter* Candidate = *It;
		if (!IsValid(Candidate) || !UAshfallHealthComponent::IsAliveActor(Candidate) || UAshfallHealthComponent::AreAllies(this, Candidate))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Candidate->GetActorLocation(), GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}

void AAshfallTrainingDummy::Think()
{
	if (!HasAuthority() || bDead || !bAttacks || GetWorldTimerManager().IsTimerActive(SwingTimer))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextAttackTime || Now < StaggerUntil)
	{
		return;
	}
	AActor* Victim = FindVictim();
	if (!Victim)
	{
		return;
	}

	// face the victim (yaw only), start the swing: the noise is made now, the hit lands after the wind-up
	FRotator Facing = (Victim->GetActorLocation() - GetActorLocation()).Rotation();
	Facing.Pitch = 0.f;
	Facing.Roll = 0.f;
	SetActorRotation(Facing);

	SwingTarget = Victim;
	NextAttackTime = Now + AttackIntervalSeconds;
	++SwingSerial;
	OnRep_Swing();   // the server (listen host) animates too
	AshfallNoise::Report(this, GetActorLocation(), AshfallNoise::Melee(), this);
	GetWorldTimerManager().SetTimer(SwingTimer, this, &AAshfallTrainingDummy::ResolveSwing, WindupSeconds, false);
}

void AAshfallTrainingDummy::ResolveSwing()
{
	AActor* Victim = SwingTarget.Get();
	SwingTarget.Reset();
	if (!HasAuthority() || bDead || !IsValid(Victim) || !UAshfallHealthComponent::IsAliveActor(Victim))
	{
		return;
	}
	// a step back during the wind-up avoids the hit (a little slack for the dummy's own turn)
	if (FVector::Dist2D(Victim->GetActorLocation(), GetActorLocation()) > AttackRangeCm * 1.15f)
	{
		return;
	}
	const FVector Chest = Victim->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	FHitResult Hit;
	Hit.Location = Chest;
	Hit.ImpactPoint = Chest;
	Hit.HitObjectHandle = FActorInstanceHandle(Victim);
	const FVector Direction = (Victim->GetActorLocation() - GetActorLocation()).GetSafeNormal();
	UGameplayStatics::ApplyPointDamage(Victim, Damage, Direction, Hit, nullptr, this, UDamageType::StaticClass());
}

void AAshfallTrainingDummy::ApplyStagger_Implementation(float Seconds, FVector FromDirection, AActor* Attacker)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	// a staggered dummy loses its swing and waits
	GetWorldTimerManager().ClearTimer(SwingTimer);
	SwingTarget.Reset();
	StaggerUntil = GetWorld()->GetTimeSeconds() + Seconds;
}

void AAshfallTrainingDummy::HandleDeath(const FAshfallDamageInfo& Info)
{
	GetWorldTimerManager().ClearTimer(SwingTimer);
	SwingTarget.Reset();
	bDead = true;
	ShowDeadState(true);
	if (RespawnSeconds > 0.f)
	{
		GetWorldTimerManager().SetTimer(RespawnTimer, this, &AAshfallTrainingDummy::Respawn, RespawnSeconds, false);
	}
}

void AAshfallTrainingDummy::Respawn()
{
	if (!HasAuthority() || !Health)
	{
		return;
	}
	Health->ResetToFull();
	NextAttackTime = GetWorld()->GetTimeSeconds() + 1.f;
	bDead = false;
	ShowDeadState(false);
}

#if !UE_BUILD_SHIPPING
// Ashfall.DebugDummyDamage <Amount>: hurts every dummy (server console). Kills it if Amount >= its health, to test death and standing up.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugDummyDamage(
	TEXT("Ashfall.DebugDummyDamage"), TEXT("Ashfall.DebugDummyDamage <Amount>: damage to every training dummy (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		const float Amount = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 50.f;
		for (TActorIterator<AAshfallTrainingDummy> It(World); It; ++It)
		{
			UGameplayStatics::ApplyDamage(*It, Amount, nullptr, nullptr, UDamageType::StaticClass());
			UE_LOG(LogAshfall, Display, TEXT("DebugDummyDamage: %s took %.0f, dead=%d"), *It->GetName(), Amount, It->IsDummyDead());
		}
	}));
#endif

// ---------------------------------------------------------------- visuals (both sides)

void AAshfallTrainingDummy::OnRep_Dead()
{
	ShowDeadState(bDead);
}

void AAshfallTrainingDummy::OnRep_Swing()
{
	StartSwingAnimation();
}

void AAshfallTrainingDummy::ShowDeadState(bool bNowDead)
{
	// lying down: the meshes tip over backwards around the feet, nothing blocks any more
	const FRotator Tilt(bNowDead ? -85.f : 0.f, 0.f, 0.f);
	const FVector Feet(0.f, 0.f, -CapsuleHalfHeight);
	for (UStaticMeshComponent* Part : { Torso.Get(), Head.Get() })
	{
		if (Part)
		{
			Part->SetVisibility(true);
		}
	}
	if (Capsule)
	{
		Capsule->SetCollisionEnabled(bNowDead ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
	if (Torso && Head && ArmPivot)
	{
		const FVector TorsoRel(0.f, 0.f, -10.f);
		const FVector HeadRel(0.f, 0.f, 78.f);
		const FVector ArmRel(10.f, 0.f, 45.f);
		const FQuat Rot = Tilt.Quaternion();
		auto Place = [&](USceneComponent* Part, const FVector& Rel)
		{
			Part->SetRelativeLocation(Feet + Rot.RotateVector(Rel - Feet));
			Part->SetRelativeRotation(Tilt);
		};
		Place(Torso, TorsoRel);
		Place(Head, HeadRel);
		Place(ArmPivot, ArmRel);
	}
	if (bNowDead)
	{
		SwingAnimTime = -1.f;
		SetActorTickEnabled(false);
	}
}

void AAshfallTrainingDummy::StartSwingAnimation()
{
	if (bDead)
	{
		return;
	}
	SwingAnimTime = 0.f;
	SetActorTickEnabled(true);
}

void AAshfallTrainingDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (SwingAnimTime < 0.f || !ArmPivot)
	{
		SetActorTickEnabled(false);
		return;
	}
	SwingAnimTime += DeltaSeconds;
	const float Alpha = FMath::Clamp(SwingAnimTime / SwingAnimSeconds, 0.f, 1.f);
	// raise slowly over the wind-up (first two thirds), then slam down and come back
	float Pitch;
	if (Alpha < 0.65f)
	{
		Pitch = FMath::Lerp(0.f, 80.f, Alpha / 0.65f);
	}
	else
	{
		const float Strike = (Alpha - 0.65f) / 0.35f;
		Pitch = Strike < 0.4f ? FMath::Lerp(80.f, -35.f, Strike / 0.4f) : FMath::Lerp(-35.f, 0.f, (Strike - 0.4f) / 0.6f);
	}
	ArmPivot->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
	if (Alpha >= 1.f)
	{
		ArmPivot->SetRelativeRotation(FRotator::ZeroRotator);
		SwingAnimTime = -1.f;
		SetActorTickEnabled(false);
	}
}
