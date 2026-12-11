#include "Combat/AshfallFirearmComponent.h"

#include "Audio/AshfallAudioSubsystem.h"
#include "Combat/AshfallCombatSettings.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallWeaponAnimInstance.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Combat/AshfallWeaponFX.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Player/AshfallPlayerState.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	const FName HandRightBone(TEXT("hand_r"));
	const FName MuzzleBone(TEXT("muzzle"));
	const FName EjectBone(TEXT("eject"));
	constexpr int32 NoSlot = -1;
	constexpr float FlashSeconds = 0.05f;
	constexpr float HitMarkerSeconds = 0.18f;
	constexpr float KillMarkerSeconds = 0.5f;
	constexpr float DryFirePause = 0.25f;
	constexpr float StanceHoldAfterShot = 0.6f;   // seconds the weapon stays up after a hip shot
	constexpr float KickImpulsePerDegree = 34.f;  // spring impulse per degree of arm kick
	constexpr float KickStiffness = 420.f;
	constexpr float KickDamping = 27.f;
	constexpr float MaxSpringStep = 1.f / 60.f;
	constexpr float ReloadBlendOut = 0.3f;        // the last part of a reload already blends back into the aim
	constexpr float RaiseSpeed = 7.f;
	constexpr float LowerSpeed = 5.f;
	constexpr float MinMoveSpeedForDirection = 5.f;
}

UAshfallFirearmComponent::UAshfallFirearmComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // only while a weapon is drawn
	SetIsReplicatedByDefault(true);
}

void UAshfallFirearmComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshfallFirearmComponent, Wielded);
	DOREPLIFETIME(UAshfallFirearmComponent, WieldedSlot);
	DOREPLIFETIME(UAshfallFirearmComponent, bAiming);
	DOREPLIFETIME(UAshfallFirearmComponent, bReloading);
}

void UAshfallFirearmComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetMesh())
	{
		return;
	}
	// every machine draws the weapon of every player, so the mesh exists everywhere
	WeaponMesh = NewObject<USkeletalMeshComponent>(Character, TEXT("AshfallFirearmMesh"));
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetupAttachment(Character->GetMesh(), HandRightBone);
	WeaponMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	WeaponMesh->RegisterComponent();
	WeaponMesh->SetHiddenInGame(true);

	FlashLight = NewObject<UPointLightComponent>(Character, TEXT("AshfallFirearmFlash"));
	FlashLight->SetupAttachment(WeaponMesh);
	FlashLight->SetCastShadows(false);
	FlashLight->SetIntensity(4000.f);
	FlashLight->SetAttenuationRadius(500.f);
	FlashLight->SetLightColor(FLinearColor(1.f, 0.75f, 0.4f));
	FlashLight->RegisterComponent();
	FlashLight->SetVisibility(false);

	FActorSpawnParameters Params;
	Params.Owner = Character;
	FX = GetWorld()->SpawnActor<AAshfallWeaponFX>(Params);

	if (UAshfallInventoryComponent* Inventory = Bag(); Inventory && Character->HasAuthority())
	{
		Inventory->OnChanged.AddUniqueDynamic(this, &UAshfallFirearmComponent::HandleBagChanged);
	}
	ApplyWieldVisuals();   // a late joiner gets Wielded with the first replication, this covers the host
}

void UAshfallFirearmComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimer);
		World->GetTimerManager().ClearTimer(FireTimer);
		World->GetTimerManager().ClearTimer(FlashTimer);
	}
	if (IsValid(FX))
	{
		FX->Destroy();
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------- helpers

UAshfallInventoryComponent* UAshfallFirearmComponent::Bag() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
}

bool UAshfallFirearmComponent::IsOwnerLocal() const
{
	return Character && Character->IsLocallyControlled();
}

/** Server: may this player handle a weapon right now? */
bool UAshfallFirearmComponent::CanAct() const
{
	const AAshfallPlayerState* PS = Character ? Character->GetPlayerState<AAshfallPlayerState>() : nullptr;
	return GetOwner()->HasAuthority() && UAshfallHealthComponent::IsAliveActor(GetOwner()) && (!PS || PS->IsAlive());
}

int32 UAshfallFirearmComponent::GetLoaded() const
{
	const UAshfallInventoryComponent* Inventory = Bag();
	return (Inventory && Wielded) ? Inventory->GetEquipped(GetWieldedSlot()).Loaded : 0;
}

int32 UAshfallFirearmComponent::GetReserve() const
{
	const UAshfallInventoryComponent* Inventory = Bag();
	if (!Inventory || !Wielded)
	{
		return 0;
	}
	const UAshfallItemDefinition* Item = Inventory->GetEquipped(GetWieldedSlot()).Item;
	return Item ? Inventory->CountAmmo_Implementation(Item->Caliber) : 0;
}

float UAshfallFirearmComponent::CurrentBloom() const
{
	const UWorld* World = GetWorld();
	if (!Wielded || !World)
	{
		return 0.f;
	}
	return FMath::Max(0.f, Bloom - Wielded->BloomRecovery * static_cast<float>(World->GetTimeSeconds() - BloomTime));
}

void UAshfallFirearmComponent::AddBloom()
{
	if (!Wielded || !GetWorld())
	{
		return;
	}
	Bloom = FMath::Min(Wielded->MaxBloom, CurrentBloom() + (bAiming ? Wielded->AimBloom : Wielded->HipBloom));
	BloomTime = GetWorld()->GetTimeSeconds();
}

float UAshfallFirearmComponent::GetSpreadDegrees() const
{
	if (!Wielded || !Character)
	{
		return 0.f;
	}
	const float Base = bAiming ? Wielded->AimSpread : Wielded->HipSpread;
	const float FullSpeed = FMath::Max(1.f, UAshfallCombatSettings::Get()->FullMoveSpreadSpeed);
	const float Moving = FMath::Clamp(Character->GetVelocity().Size2D() / FullSpeed, 0.f, 1.f) * Wielded->MoveSpread;
	const float Air = Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() ? Wielded->AirSpread : 0.f;
	return Base + Moving + Air + CurrentBloom();
}

float UAshfallFirearmComponent::GetHitMarkerAlpha() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const float Span = bLastHitKilled ? KillMarkerSeconds : HitMarkerSeconds;
	return FMath::Clamp(1.f - static_cast<float>(World->GetTimeSeconds() - HitMarkerStart) / Span, 0.f, 1.f);
}

FVector UAshfallFirearmComponent::MuzzleLocation() const
{
	if (WeaponMesh && WeaponMesh->DoesSocketExist(MuzzleBone))
	{
		return WeaponMesh->GetSocketLocation(MuzzleBone);
	}
	return Character ? Character->GetActorLocation() : FVector::ZeroVector;
}

// ---------------------------------------------------------------------------------------------- input (owner)

void UAshfallFirearmComponent::ToggleWield(EAshfallEquipSlot Slot)
{
	const bool bSame = Wielded && GetWieldedSlot() == Slot;
	Server_Wield(bSame ? NoSlot : static_cast<int32>(Slot));
}

void UAshfallFirearmComponent::Holster()
{
	ReleaseFire();
	Server_Wield(NoSlot);
}

void UAshfallFirearmComponent::PressFire()
{
	if (!Wielded)
	{
		return;
	}
	bFireHeld = true;
	FireOnce();
	if (Wielded && Wielded->bAutomatic && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(FireTimer, this, &UAshfallFirearmComponent::FireOnce, FMath::Max(0.03f, Wielded->FireInterval), true);
	}
}

void UAshfallFirearmComponent::ReleaseFire()
{
	bFireHeld = false;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(FireTimer);
	}
}

void UAshfallFirearmComponent::SetAimHeld(bool bAim)
{
	bAimHeld = bAim;
	if (!Wielded && bAim)
	{
		return;   // nothing in the hands: the key does nothing, but letting go still reaches the server
	}
	bAiming = bAim;   // predicted on the owner, the server value arrives with the next replication
	Server_SetAiming(bAim);
}

void UAshfallFirearmComponent::RequestReload()
{
	if (Wielded && !bReloading)
	{
		Server_Reload();
	}
}

void UAshfallFirearmComponent::FireOnce()
{
	UWorld* World = GetWorld();
	AController* Controller = Character ? Character->GetController() : nullptr;
	if (!Wielded || !World || !Controller || !bFireHeld || bReloading)
	{
		ReleaseFire();
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LocalLastShotTime < Wielded->FireInterval * UAshfallCombatSettings::Get()->FireIntervalTolerance)
	{
		return;   // a click that came too soon after the last shot
	}
	if (GetLoaded() <= 0)
	{
		UAshfallAudioSubsystem::Play(this, Wielded->DryFireSound, MuzzleLocation(), EAshfallSoundCategory::WeaponHandling);
		LocalLastShotTime = Now + DryFirePause;
		ReleaseFire();
		if (GetReserve() > 0)
		{
			RequestReload();
		}
		return;
	}
	LocalLastShotTime = Now;
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	PlayShotCosmetics();
	AddBloom();
	Server_Fire(ViewLocation, ViewRotation.Vector(), FMath::Rand());
}

// ---------------------------------------------------------------------------------------------- server: wield

void UAshfallFirearmComponent::Server_Wield_Implementation(int32 Slot)
{
	ServerWield(Slot);
}

void UAshfallFirearmComponent::ServerWield(int32 Slot)
{
	UAshfallInventoryComponent* Inventory = Bag();
	if (!GetOwner()->HasAuthority() || !Inventory)
	{
		return;
	}
	UAshfallWeaponDefinition* NewWeapon = nullptr;
	if (Slot != NoSlot)
	{
		if (!CanAct() || Slot < 0 || Slot >= static_cast<int32>(EAshfallEquipSlot::Count))
		{
			return;
		}
		const FAshfallItemStack& Held = Inventory->GetEquipped(static_cast<EAshfallEquipSlot>(Slot));
		NewWeapon = Held.IsValid() ? Held.Item->Weapon.Get() : nullptr;
		if (!NewWeapon)
		{
			return;   // nothing that shoots in this slot
		}
	}
	if (NewWeapon == Wielded && (NewWeapon == nullptr || WieldedSlot == Slot))
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	bReloading = false;
	bAiming = false;
	Bloom = 0.f;
	Wielded = NewWeapon;
	WieldedSlot = static_cast<uint8>(Slot == NoSlot ? 0 : Slot);
	ApplyWieldVisuals();
	ApplyReloadVisuals();
}

void UAshfallFirearmComponent::ForceHolster()
{
	if (GetOwner()->HasAuthority())
	{
		ServerWield(NoSlot);
	}
}

void UAshfallFirearmComponent::HandleBagChanged()
{
	// the drawn weapon was unequipped, dropped or swapped: the hands are empty
	const UAshfallInventoryComponent* Inventory = Bag();
	if (!Wielded || !Inventory)
	{
		return;
	}
	const FAshfallItemStack& Held = Inventory->GetEquipped(GetWieldedSlot());
	if (!Held.IsValid() || Held.Item->Weapon != Wielded)
	{
		ServerWield(NoSlot);
	}
}

void UAshfallFirearmComponent::Server_SetAiming_Implementation(bool bAim)
{
	if (CanAct() && Wielded)
	{
		bAiming = bAim;
	}
	else if (!bAim)
	{
		bAiming = false;
	}
}

// ---------------------------------------------------------------------------------------------- server: reload

void UAshfallFirearmComponent::Server_Reload_Implementation()
{
	UAshfallInventoryComponent* Inventory = Bag();
	if (!CanAct() || !Wielded || !Inventory || bReloading)
	{
		return;
	}
	const FAshfallItemStack& Held = Inventory->GetEquipped(GetWieldedSlot());
	if (!Held.IsValid() || Held.Loaded >= Wielded->MagazineSize || Inventory->CountAmmo_Implementation(Held.Item->Caliber) <= 0)
	{
		return;
	}
	bReloading = true;
	AshfallNoise::Report(this, Character->GetActorLocation(), AshfallNoise::Reload(), Character);
	ApplyReloadVisuals();
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &UAshfallFirearmComponent::ServerFinishReload,
		FMath::Max(0.1f, Wielded->ReloadDuration), false);
}

void UAshfallFirearmComponent::ServerFinishReload()
{
	UAshfallInventoryComponent* Inventory = Bag();
	bReloading = false;
	if (CanAct() && Wielded && Inventory)
	{
		const FAshfallItemStack& Held = Inventory->GetEquipped(GetWieldedSlot());
		if (Held.IsValid() && Held.Item->Weapon == Wielded)
		{
			const int32 Missing = FMath::Max(0, Wielded->MagazineSize - Held.Loaded);
			const int32 Taken = Inventory->TakeAmmo_Implementation(Held.Item->Caliber, Missing);
			Inventory->SetEquippedLoaded(GetWieldedSlot(), Held.Loaded + Taken);
		}
	}
	ApplyReloadVisuals();
}

// ---------------------------------------------------------------------------------------------- server: shot

bool UAshfallFirearmComponent::TraceShot(FHitResult& OutHit, const FVector& From, const FVector& To) const
{
	// the level is traced exactly, living bodies against their physics shapes so a hit knows its bone
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallFirearmShot), true, GetOwner());
	const bool bPrecise = GetWorld()->LineTraceSingleByChannel(OutHit, From, To, ECC_Visibility, Params);
	Params.bTraceComplex = false;
	FHitResult Body;
	if (GetWorld()->LineTraceSingleByChannel(Body, From, bPrecise ? OutHit.ImpactPoint : To, ECC_Visibility, Params)
		&& Body.GetActor() && Body.GetActor()->FindComponentByClass<UAshfallHealthComponent>())
	{
		OutHit = Body;
		return true;
	}
	return bPrecise;
}

void UAshfallFirearmComponent::Server_Fire_Implementation(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction, int32 Seed)
{
	ServerFireShot(Origin, Direction, Seed);
}

void UAshfallFirearmComponent::ServerFireShot(const FVector& Origin, const FVector& Direction, int32 Seed)
{
	UAshfallInventoryComponent* Inventory = Bag();
	const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
	AController* Controller = Character ? Character->GetController() : nullptr;
	if (!CanAct() || !Wielded || !Inventory || !Controller || bReloading)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const FAshfallItemStack& Held = Inventory->GetEquipped(GetWieldedSlot());
	if (!Held.IsValid() || Held.Item->Weapon != Wielded || Held.Loaded <= 0)
	{
		return;
	}
	if (Now - LastShotTime < Wielded->FireInterval * Settings->FireIntervalTolerance)
	{
		return;   // faster than the weapon can shoot
	}
	if (!Direction.IsNormalized() || FVector::Dist(Origin, Character->GetActorLocation()) > Settings->MaxShotOriginErrorCm)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Shot of '%s' refused: bad direction or it starts %.0f cm from the player."),
			*GetNameSafe(GetOwner()), FVector::Dist(Origin, Character->GetActorLocation()));
		return;
	}
	LastShotTime = Now;
	Inventory->SetEquippedLoaded(GetWieldedSlot(), Held.Loaded - 1);
	AshfallNoise::Report(this, Character->GetActorLocation(),
		Wielded->NoiseTag.IsValid() ? Wielded->NoiseTag : AshfallNoise::Gunshot(), Character);

	// ---- the bullet goes to a random point inside the cone the crosshair shows
	FRandomStream Stream(Seed);
	const FVector Aim = Stream.VRandCone(Direction, FMath::DegreesToRadians(GetSpreadDegrees()));
	AddBloom();

	// start level with the character so nothing between camera and player is hit; a wall between chest and start stops the bullet
	const FVector Chest = Character->GetActorLocation() + FVector(0.f, 0.f, 45.f);
	const float Skip = FMath::Max(0.f, FVector::DotProduct(Character->GetActorLocation() - Origin, Aim));
	const FVector Start = Origin + Aim * Skip;
	const FVector End = Start + Aim * Settings->MaxShotRangeCm;
	FHitResult Hit;
	bool bHit = TraceShot(Hit, Start, End);
	FHitResult Block;
	if (TraceShot(Block, Chest, Start) && (!bHit || FVector::DistSquared(Block.ImpactPoint, Hit.ImpactPoint) > 25.f))
	{
		Hit = Block;
		bHit = true;
	}

	bool bKill = false;
	bool bDamaged = false;
	if (bHit && Hit.GetActor())
	{
		AActor* Victim = Hit.GetActor();
		const UAshfallHealthComponent* Health = Victim->FindComponentByClass<UAshfallHealthComponent>();
		const bool bWasAlive = Health && !Health->IsDead();
		const float HealthBefore = Health ? Health->GetHealth() : 0.f;
		UGameplayStatics::ApplyPointDamage(Victim, Wielded->Damage, Aim, Hit, Controller, GetOwner(), UDamageType::StaticClass());
		bDamaged = bWasAlive && Health->GetHealth() < HealthBefore;
		bKill = bWasAlive && Health->IsDead();
		if (UPrimitiveComponent* Component = Hit.GetComponent(); Component && Component->IsSimulatingPhysics(Hit.BoneName))
		{
			Component->AddImpulseAtLocation(Aim * Wielded->Damage * 60.f, Hit.ImpactPoint, Hit.BoneName);
		}
	}
	const bool bOnWorld = bHit && Hit.GetActor() && !Hit.GetActor()->FindComponentByClass<UAshfallHealthComponent>();
	Multicast_ShotFX(bHit ? Hit.ImpactPoint : End, bHit ? Hit.ImpactNormal : -Aim, bHit, bOnWorld);
	if (bDamaged)
	{
		Client_HitConfirm(bKill);
	}
}

// ---------------------------------------------------------------------------------------------- effects (every machine)

void UAshfallFirearmComponent::Multicast_ShotFX_Implementation(FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal, bool bHit, bool bOnWorld)
{
	if (!Wielded || !WeaponMesh)
	{
		return;
	}
	if (!IsOwnerLocal())
	{
		PlayShotCosmetics();   // the shooter's machine did that the moment the trigger was pulled
	}
	if (FX)
	{
		FX->Tracer(MuzzleLocation(), ImpactPoint);
		if (bHit && bOnWorld)
		{
			FHitResult Fake;
			Fake.ImpactPoint = ImpactPoint;
			Fake.ImpactNormal = ImpactNormal;
			Fake.Location = ImpactPoint;
			FX->Impact(Fake, false);   // no component to put a decal on: sparks and smoke only
		}
	}
}

void UAshfallFirearmComponent::Client_HitConfirm_Implementation(bool bKill)
{
	if (const UWorld* World = GetWorld())
	{
		HitMarkerStart = World->GetTimeSeconds();
		bLastHitKilled = bKill;
	}
}

void UAshfallFirearmComponent::PlayShotCosmetics()
{
	if (!Wielded || !WeaponMesh || !Character)
	{
		return;
	}
	if (UAnimSequence* Anim = Wielded->FireAnim)
	{
		WeaponMesh->PlayAnimation(Anim, false);
	}
	KickVelocity += Wielded->ArmKick * KickImpulsePerDegree;
	KickSide = FMath::FRandRange(-1.f, 1.f);
	RaiseHold = StanceHoldAfterShot;
	ShotAge = 0.f;
	if (Wielded->FireSounds.Num())
	{
		UAshfallAudioSubsystem::Play(this, Wielded->FireSounds[FMath::RandHelper(Wielded->FireSounds.Num())], MuzzleLocation(),
			EAshfallSoundCategory::Gunshot, 1.f, FMath::FRandRange(0.96f, 1.04f));
	}
	if (FlashLight && GetWorld())
	{
		FlashLight->SetWorldLocation(MuzzleLocation());
		FlashLight->SetVisibility(true);
		GetWorld()->GetTimerManager().SetTimer(FlashTimer, this, &UAshfallFirearmComponent::HideFlash, FlashSeconds, false);
	}
	if (FX && WeaponMesh->DoesSocketExist(EjectBone))
	{
		const FVector Forward = WeaponMesh->GetForwardVector();
		const FVector Right = WeaponMesh->GetRightVector();
		const FVector Up = WeaponMesh->GetUpVector();
		const FVector Carried = Character->GetVelocity();
		FX->Smoke(MuzzleLocation() + Forward * 6.f, Carried + Forward * FMath::FRandRange(40.f, 130.f) + FMath::VRand() * 18.f,
			2.5f, FMath::FRandRange(12.f, 20.f), FMath::FRandRange(0.3f, 0.7f), 0.12f);
		const FTransform Eject(WeaponMesh->GetComponentRotation(), WeaponMesh->GetSocketLocation(EjectBone));
		FX->Casing(Wielded->CasingMesh, Eject, Carried + Right * FMath::FRandRange(150.f, 240.f)
			+ Up * FMath::FRandRange(100.f, 190.f) - Forward * FMath::FRandRange(10.f, 70.f));
	}
}

void UAshfallFirearmComponent::HideFlash()
{
	if (FlashLight)
	{
		FlashLight->SetVisibility(false);
	}
}

void UAshfallFirearmComponent::OnRep_Wielded()
{
	ApplyWieldVisuals();
	if (!Wielded)
	{
		ReleaseFire();
	}
}

void UAshfallFirearmComponent::OnRep_Aiming() {}

void UAshfallFirearmComponent::OnRep_Reloading()
{
	ApplyReloadVisuals();
}

void UAshfallFirearmComponent::ApplyWieldVisuals()
{
	OnWieldChanged.Broadcast();   // the melee weapon hides while a gun is drawn
	if (!WeaponMesh)
	{
		return;
	}
	if (!Wielded || !Wielded->Mesh)
	{
		WeaponMesh->SetHiddenInGame(true);
		SetPoseAnimation(false);
		return;
	}
	EquipClock = 0.f;
	RaisedAlpha = 0.f;
	SetPoseAnimation(true);
	WeaponMesh->SetSkeletalMesh(Wielded->Mesh);
	const FQuat Rotation = FRotationMatrix::MakeFromXZ(Wielded->AttachForward, Wielded->AttachUp).ToQuat();
	WeaponMesh->SetRelativeLocationAndRotation(Wielded->AttachLocation, Rotation);
	WeaponMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	if (Wielded->FireAnim)
	{
		WeaponMesh->SetAnimation(Wielded->FireAnim);
		WeaponMesh->SetPosition(Wielded->FireAnim->GetPlayLength(), false);   // rest pose: slide forward
	}
	WeaponMesh->SetHiddenInGame(false);
	UAshfallAudioSubsystem::Play(this, Wielded->EquipSound, MuzzleLocation(), EAshfallSoundCategory::WeaponHandling);
}

void UAshfallFirearmComponent::ApplyReloadVisuals()
{
	const bool bWas = bShownReloading;
	bShownReloading = bReloading;
	if (bReloading && !bWas)
	{
		ReloadClock = 0.f;
	}
	else if (!bReloading)
	{
		ReloadClock = -1.f;
	}
	if (!Wielded || !WeaponMesh || bWas == bReloading)
	{
		return;
	}
	if (bReloading)
	{
		const bool bEmpty = GetLoaded() <= 0;
		if (UAnimSequence* Anim = (bEmpty && Wielded->ReloadEmptyAnim) ? Wielded->ReloadEmptyAnim.Get() : Wielded->ReloadAnim.Get())
		{
			WeaponMesh->PlayAnimation(Anim, false);
		}
		UAshfallAudioSubsystem::Play(this, Wielded->MagOutSound, MuzzleLocation(), EAshfallSoundCategory::WeaponHandling);
	}
	else
	{
		UAshfallAudioSubsystem::Play(this, Wielded->MagInSound, MuzzleLocation(), EAshfallSoundCategory::WeaponHandling);
	}
}

// ---------------------------------------------------------------------------------------------- pose

void UAshfallFirearmComponent::SetPoseAnimation(bool bArmed)
{
	USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	if (!Body)
	{
		return;
	}
	if (bArmed && !bPoseAnimation)
	{
		UnarmedAnimClass = Body->GetAnimClass();
		Body->SetAnimInstanceClass(UAshfallWeaponAnimInstance::StaticClass());
	}
	else if (!bArmed && bPoseAnimation && UnarmedAnimClass)
	{
		Body->SetAnimInstanceClass(UnarmedAnimClass);
	}
	bPoseAnimation = bArmed;
	SetComponentTickEnabled(bArmed);
}

void UAshfallFirearmComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Wielded || !Character)
	{
		SetComponentTickEnabled(false);
		return;
	}
	// visual recoil: a stiff damped spring
	const float Step = FMath::Min(DeltaTime, MaxSpringStep);
	KickVelocity += (-Kick * KickStiffness - KickVelocity * KickDamping) * Step;
	Kick += KickVelocity * Step;
	EquipClock += DeltaTime;
	ShotAge += DeltaTime;
	RaiseHold = FMath::Max(0.f, RaiseHold - DeltaTime);
	if (ReloadClock >= 0.f)
	{
		ReloadClock += DeltaTime;
	}
	const bool bReloadBlocks = bReloading && ReloadClock < Wielded->ReloadDuration - ReloadBlendOut;
	const bool bRaise = (bAiming || bFireHeld || RaiseHold > 0.f) && !bReloadBlocks;
	RaisedAlpha = FMath::FInterpConstantTo(RaisedAlpha, bRaise ? 1.f : 0.f, DeltaTime, bRaise ? RaiseSpeed : LowerSpeed);
	FeedAnimation(DeltaTime);
}

void UAshfallFirearmComponent::FeedAnimation(float DeltaTime)
{
	UAshfallWeaponAnimInstance* Instance = Cast<UAshfallWeaponAnimInstance>(Character->GetMesh()->GetAnimInstance());
	if (!Instance)
	{
		return;
	}
	FAshfallWeaponAnimState& State = Instance->State;
	State.Weapon = Wielded;
	State.RaisedAlpha = RaisedAlpha;
	State.AimPitch = FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch);   // replicated view pitch on other machines
	State.ReloadTime = ReloadClock;
	State.EquipTime = EquipClock;
	State.Kick = FMath::Max(0.f, Kick);
	State.KickSide = KickSide;
	if (Wielded->MagazineMesh)
	{
		State.MagazineCenter = Wielded->MagazineMesh->GetBounds().Origin;
		State.MagazineHalfHeight = Wielded->MagazineMesh->GetBounds().BoxExtent.Z;
	}
	const FVector Velocity = Character->GetVelocity();
	State.Speed = Velocity.Size2D();
	if (State.Speed > MinMoveSpeedForDirection)
	{
		const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(Velocity);
		State.Direction = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	}
	State.bCrouched = Character->bIsCrouched;
	State.bFalling = Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling();
}
