#include "Combat/AshfallMeleeComponent.h"

#include "Combat/AshfallCombatSettings.h"
#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallStaggerInterface.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerState.h"
#include "Survival/AshfallSurvivalStatsComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

UAshfallMeleeComponent::UAshfallMeleeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // only during a swing
	SetIsReplicatedByDefault(true);
}

void UAshfallMeleeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshfallMeleeComponent, HeldItem);
}

void UAshfallMeleeComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetMesh())
	{
		return;
	}
	// every machine draws the weapon of every player
	HeldMesh = NewObject<UStaticMeshComponent>(Character, TEXT("AshfallMeleeMesh"));
	HeldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldMesh->SetCastShadow(false);
	HeldMesh->SetupAttachment(Character->GetMesh(), HandBone);
	HeldMesh->RegisterComponent();
	HeldMesh->SetHiddenInGame(true);

	if (UAshfallFirearmComponent* Firearm = Character->FindComponentByClass<UAshfallFirearmComponent>())
	{
		Firearm->OnWieldChanged.AddUObject(this, &UAshfallMeleeComponent::ApplyHeldVisuals);
	}
	if (UAshfallInventoryComponent* Inventory = Bag(); Inventory && Character->HasAuthority())
	{
		Inventory->OnChanged.AddUniqueDynamic(this, &UAshfallMeleeComponent::HandleBagChanged);
		ServerRefreshHeld();
	}
	ApplyHeldVisuals();
}

void UAshfallMeleeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitTimer);
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------- helpers

UAshfallInventoryComponent* UAshfallMeleeComponent::Bag() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
}

bool UAshfallMeleeComponent::IsOwnerLocal() const
{
	return Character && Character->IsLocallyControlled();
}

bool UAshfallMeleeComponent::CanAct() const
{
	const AAshfallPlayerState* PS = Character ? Character->GetPlayerState<AAshfallPlayerState>() : nullptr;
	return GetOwner()->HasAuthority() && UAshfallHealthComponent::IsAliveActor(GetOwner()) && (!PS || PS->IsAlive());
}

const UAshfallItemDefinition* UAshfallMeleeComponent::EquippedMelee() const
{
	const UAshfallInventoryComponent* Inventory = Bag();
	if (!Inventory)
	{
		return nullptr;
	}
	const FAshfallItemStack& Held = Inventory->GetEquipped(EAshfallEquipSlot::Primary);
	return (Held.IsValid() && Held.Item->IsMelee()) ? Held.Item.Get() : nullptr;
}

bool UAshfallMeleeComponent::HasMeleeWeapon() const
{
	return EquippedMelee() != nullptr;
}

// ---------------------------------------------------------------------------------------------- input (owner)

void UAshfallMeleeComponent::PressSwing()
{
	const UAshfallItemDefinition* Item = EquippedMelee();
	UWorld* World = GetWorld();
	if (!Item || !World || !Character)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now < LocalNextSwingTime)
	{
		return;
	}
	if (const UAshfallSurvivalStatsComponent* Stats = Character->FindComponentByClass<UAshfallSurvivalStatsComponent>();
		Stats && (Stats->IsExhausted() || Stats->GetStamina() <= 0.f))
	{
		return;   // the server would refuse as well
	}
	const FAshfallMeleeStats& Melee = Item->Melee;
	LocalNextSwingTime = Now + Melee.WindupSeconds + Melee.RecoverSeconds;
	StartSwingVisual(Melee.WindupSeconds, Melee.RecoverSeconds);   // at once, the server's multicast skips the owner
	Server_Swing();
}

// ---------------------------------------------------------------------------------------------- server: swing

void UAshfallMeleeComponent::Server_Swing_Implementation()
{
	const UAshfallItemDefinition* Item = EquippedMelee();
	UWorld* World = GetWorld();
	if (!Item || !World || !Character || !CanAct())
	{
		return;
	}
	if (const UAshfallFirearmComponent* Firearm = Character->FindComponentByClass<UAshfallFirearmComponent>(); Firearm && Firearm->IsWielding())
	{
		return;   // the left button shoots while a gun is drawn
	}
	const double Now = World->GetTimeSeconds();
	if (Now < NextSwingTime - UAshfallCombatSettings::Get()->MeleeSwingToleranceSeconds)
	{
		return;   // still swinging
	}
	const FAshfallMeleeStats& Melee = Item->Melee;
	if (UAshfallSurvivalStatsComponent* Stats = Character->FindComponentByClass<UAshfallSurvivalStatsComponent>();
		Stats && !Stats->TrySpendStamina(Melee.StaminaCost))
	{
		return;   // too tired
	}
	NextSwingTime = Now + Melee.WindupSeconds + Melee.RecoverSeconds;
	AshfallNoise::Report(this, Character->GetActorLocation(), Melee.NoiseTag.IsValid() ? Melee.NoiseTag : AshfallNoise::Melee(), Character);
	Multicast_Swing(Melee.WindupSeconds, Melee.RecoverSeconds);
	World->GetTimerManager().SetTimer(HitTimer, this, &UAshfallMeleeComponent::ServerResolveHit, Melee.WindupSeconds, false);
}

void UAshfallMeleeComponent::CancelSwing()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitTimer);
	}
}

void UAshfallMeleeComponent::ServerResolveHit()
{
	const UAshfallItemDefinition* Item = EquippedMelee();
	if (!Item || !Character || !CanAct())
	{
		return;   // the weapon was put away or the player died during the wind-up
	}
	const FAshfallMeleeStats& Melee = Item->Melee;
	AController* Controller = Character->GetController();
	const FVector Dir = (Controller ? Controller->GetControlRotation() : Character->GetActorRotation()).Vector();
	const FVector Start = Character->GetActorLocation() + FVector(0.f, 0.f, 45.f);
	const FVector End = Start + Dir * Melee.RangeCm;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallMeleeSweep), false, Character);
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Melee.RadiusCm), Params))
	{
		return;
	}
	AActor* Victim = Hit.GetActor();
	UAshfallHealthComponent* Health = Victim ? Victim->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	if (!Health || Health->IsDead())
	{
		return;   // a wall or a corpse stops the swing
	}
	UGameplayStatics::ApplyPointDamage(Victim, Melee.Damage, Dir, Hit, Controller, GetOwner(), UDamageType::StaticClass());
	const bool bKilled = Health->IsDead();
	UE_LOG(LogAshfall, Log, TEXT("Melee: '%s' hit '%s' with %s for %.0f%s."), *GetNameSafe(GetOwner()), *GetNameSafe(Victim),
		*GetNameSafe(Item), Melee.Damage, bKilled ? TEXT(" (kill)") : TEXT(""));

	if (UPrimitiveComponent* Component = Hit.GetComponent(); Component && Component->IsSimulatingPhysics(Hit.BoneName))
	{
		Component->AddImpulseAtLocation(Dir * Melee.Damage * 80.f, Hit.ImpactPoint, Hit.BoneName);
	}
	if (!bKilled)
	{
		if (ACharacter* Hurt = Cast<ACharacter>(Victim); Hurt && Melee.KnockbackSpeed > 0.f)
		{
			Hurt->LaunchCharacter(Dir.GetSafeNormal2D() * Melee.KnockbackSpeed + FVector(0.f, 0.f, 80.f), true, false);
		}
		if (Melee.StaggerSeconds > 0.f && Victim->Implements<UAshfallStaggerInterface>())
		{
			IAshfallStaggerInterface::Execute_ApplyStagger(Victim, Melee.StaggerSeconds, Dir, GetOwner());
		}
	}
	OnMeleeHit.Broadcast(Victim, bKilled, Hit);
}

// ---------------------------------------------------------------------------------------------- held weapon and swing (every machine)

void UAshfallMeleeComponent::HandleBagChanged()
{
	ServerRefreshHeld();
}

void UAshfallMeleeComponent::ServerRefreshHeld()
{
	const UAshfallItemDefinition* Item = EquippedMelee();
	if (HeldItem.Get() != Item)
	{
		HeldItem = const_cast<UAshfallItemDefinition*>(Item);
		ApplyHeldVisuals();   // the host draws it too; clients get OnRep_HeldItem
	}
}

void UAshfallMeleeComponent::OnRep_HeldItem()
{
	ApplyHeldVisuals();
}

void UAshfallMeleeComponent::ApplyHeldVisuals()
{
	if (!HeldMesh)
	{
		return;
	}
	const UAshfallFirearmComponent* Firearm = Character ? Character->FindComponentByClass<UAshfallFirearmComponent>() : nullptr;
	const bool bGunDrawn = Firearm && Firearm->IsWielding();
	UStaticMesh* Mesh = HeldItem ? HeldItem->WorldMesh.Get() : nullptr;
	if (!Mesh || bGunDrawn)
	{
		HeldMesh->SetHiddenInGame(true);
		return;
	}
	HeldMesh->SetStaticMesh(Mesh);
	HeldMesh->SetRelativeScale3D(FVector(HeldItem->WorldScale));
	HeldMesh->SetRelativeLocation(HoldLocation);
	HeldMesh->SetRelativeRotation(FRotationMatrix::MakeFromXZ(HoldForward, HoldUp).Rotator());
	HeldMesh->SetHiddenInGame(false);
}

void UAshfallMeleeComponent::Multicast_Swing_Implementation(float WindupSeconds, float RecoverSeconds)
{
	if (!IsOwnerLocal())   // the owner started the visual when it pressed the button
	{
		StartSwingVisual(WindupSeconds, RecoverSeconds);
	}
}

void UAshfallMeleeComponent::StartSwingVisual(float WindupSeconds, float RecoverSeconds)
{
	SwingWindup = FMath::Max(0.05f, WindupSeconds);
	SwingRecover = FMath::Max(0.05f, RecoverSeconds);
	SwingClock = 0.f;
	SetComponentTickEnabled(true);
}

void UAshfallMeleeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (SwingClock < 0.f || !HeldMesh)
	{
		SetComponentTickEnabled(false);
		return;
	}
	SwingClock += DeltaTime;
	float Angle = 0.f;   // degrees about the hand's lateral axis, positive = weapon tip up
	if (SwingClock < SwingWindup)
	{
		const float U = SwingClock / SwingWindup;
		Angle = U < 0.5f ? SwingRaiseDegrees * FMath::SmoothStep(0.f, 1.f, U / 0.5f)
			: FMath::Lerp(SwingRaiseDegrees, -SwingDownDegrees, FMath::Square((U - 0.5f) / 0.5f));
	}
	else if (SwingClock < SwingWindup + SwingRecover)
	{
		Angle = -SwingDownDegrees * (1.f - FMath::SmoothStep(0.f, 1.f, (SwingClock - SwingWindup) / SwingRecover));
	}
	else
	{
		SwingClock = -1.f;
	}
	const FQuat Hold = FRotationMatrix::MakeFromXZ(HoldForward, HoldUp).ToQuat();
	HeldMesh->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Angle)) * Hold);
}
