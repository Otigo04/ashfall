#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "AshfallFirearmComponent.generated.h"

class AAshfallWeaponFX;
class ACharacter;
class UAshfallInventoryComponent;
class UAnimInstance;
class UAshfallWeaponDefinition;
class UPointLightComponent;
class USkeletalMeshComponent;

/**
 * Firearms of a player, server authoritative. The weapon itself is an item in an equipment slot (rounds in the
 * magazine live in the item stack, spare rounds are loose ammo items in the bag). This component decides which slot
 * is drawn, aims, fires and reloads.
 *
 * Flow: the owning client asks (Server_Wield / Server_SetAiming / Server_Fire / Server_Reload), the server checks
 * state, rate of fire, magazine and where the shot starts, rolls the spread, traces and applies damage. Everybody
 * sees the shot through Multicast_ShotFX, the shooter also gets Client_HitConfirm. The state everybody needs to draw
 * the weapon (which one, aiming, reloading) replicates; nothing here ticks.
 *
 * Input comes from the player controller. Weapon values live in the UAshfallWeaponDefinition of the item,
 * global rules in UAshfallCombatSettings.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallFirearmComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallFirearmComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	// ---- Input of the local player (called by the controller)
	/** Draws the weapon in this slot; the slot that is already drawn is holstered. */
	void ToggleWield(EAshfallEquipSlot Slot);
	void Holster();
	void PressFire();
	void ReleaseFire();
	void SetAimHeld(bool bAim);
	void RequestReload();

	// ---- Server: the player died or lost the weapon
	void ForceHolster();

	// ---- State for the HUD and animation
	const UAshfallWeaponDefinition* GetWielded() const { return Wielded; }
	bool IsWielding() const { return Wielded != nullptr; }
	EAshfallEquipSlot GetWieldedSlot() const { return static_cast<EAshfallEquipSlot>(WieldedSlot); }
	bool IsAiming() const { return bAiming; }
	bool IsReloading() const { return bReloading; }
	/** Rounds in the magazine of the drawn weapon (the owner knows it from the replicated equipment). */
	int32 GetLoaded() const;
	/** Loose rounds of the right calibre in the bag. */
	int32 GetReserve() const;
	/** Half angle of the shot cone in degrees right now (what the crosshair shows). */
	float GetSpreadDegrees() const;
	/** 1 right after a hit, fading to 0. */
	float GetHitMarkerAlpha() const;
	bool WasLastHitAKill() const { return bLastHitKilled; }

	/** Every machine: the drawn weapon changed (other systems that show something in the hand listen). */
	FSimpleMulticastDelegate OnWieldChanged;

	UFUNCTION(Server, Reliable) void Server_Wield(int32 Slot);
	UFUNCTION(Server, Reliable) void Server_SetAiming(bool bAim);
	UFUNCTION(Server, Reliable) void Server_Fire(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction, int32 Seed);
	UFUNCTION(Server, Reliable) void Server_Reload();
	UFUNCTION(NetMulticast, Unreliable) void Multicast_ShotFX(FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal, bool bHit, bool bOnWorld);
	UFUNCTION(Client, Unreliable) void Client_HitConfirm(bool bKill);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool CanAct() const;
	UAshfallInventoryComponent* Bag() const;
	void ServerWield(int32 Slot);
	void ServerFinishReload();
	void ServerFireShot(const FVector& Origin, const FVector& Direction, int32 Seed);
	bool TraceShot(FHitResult& OutHit, const FVector& From, const FVector& To) const;
	void AddBloom();
	float CurrentBloom() const;

	UFUNCTION() void OnRep_Wielded();
	UFUNCTION() void OnRep_Aiming();
	UFUNCTION() void OnRep_Reloading();
	UFUNCTION() void HandleBagChanged();

	/** Owner machine: one trigger pull (sound, flash, request), repeated by a timer for automatic weapons. */
	void FireOnce();
	void PlayShotCosmetics();
	void ApplyWieldVisuals();
	void ApplyReloadVisuals();
	void HideFlash();
	FVector MuzzleLocation() const;
	bool IsOwnerLocal() const;

	UPROPERTY(ReplicatedUsing = OnRep_Wielded) TObjectPtr<UAshfallWeaponDefinition> Wielded = nullptr;
	/** EAshfallEquipSlot of the drawn weapon, only meaningful while Wielded is set. */
	UPROPERTY(Replicated) uint8 WieldedSlot = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Aiming) bool bAiming = false;
	UPROPERTY(ReplicatedUsing = OnRep_Reloading) bool bReloading = false;

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> WeaponMesh;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;
	UPROPERTY(Transient) TObjectPtr<AAshfallWeaponFX> FX;

	// server
	double LastShotTime = -1000.0;
	FTimerHandle ReloadTimer;
	// both server and owner (each keeps its own estimate, the server's counts)
	float Bloom = 0.f;
	double BloomTime = 0.0;
	// owner machine
	bool bFireHeld = false;
	bool bAimHeld = false;
	double LocalLastShotTime = -1000.0;
	FTimerHandle FireTimer;
	double HitMarkerStart = -1000.0;
	bool bLastHitKilled = false;
	FTimerHandle FlashTimer;
	bool bShownReloading = false;

	// ---- Drawing the pose (every machine, only while a weapon is drawn: the tick sleeps otherwise)
	void SetPoseAnimation(bool bArmed);
	void FeedAnimation(float DeltaTime);
	UPROPERTY(Transient) TSubclassOf<UAnimInstance> UnarmedAnimClass;
	bool bPoseAnimation = false;
	float RaisedAlpha = 0.f;     // weapon brought up into the sights, 0..1
	float RaiseHold = 0.f;       // seconds the weapon stays up after a shot
	float EquipClock = 100.f;    // seconds since the weapon was drawn
	float ReloadClock = -1.f;    // seconds since the reload started, negative when not reloading
	float Kick = 0.f;            // visual recoil: a stiff damped spring
	float KickVelocity = 0.f;
	float KickSide = 0.f;
	float ShotAge = 100.f;
};
