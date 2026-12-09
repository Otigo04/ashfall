#pragma once

#include "CoreMinimal.h"
#include "Audio/AshfallAudioSettings.h"
#include "Components/ActorComponent.h"
#include "Player/AshfallAimStateInterface.h"
#include "AI/AshfallThreatInfoInterface.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Combat/AshfallHealthComponent.h"
#include "Inventory/AshfallItemInterfaces.h"
#include "AshfallWeaponComponent.generated.h"

class ACharacter;
class AAshfallWeaponFX;
class APlayerController;
class UAnimInstance;
class UAshfallCrosshairWidget;
class UAshfallWeaponCameraModifier;
class UAshfallWeaponDefinition;
class UBoxComponent;
class USoundBase;
class UInputAction;
class UInputMappingContext;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FAshfallOnWeaponDropped, UAshfallWeaponDefinition*, Weapon, int32, Loaded,
	UPrimitiveComponent*, Body, UMeshComponent*, Mesh);

USTRUCT()
struct FAshfallAmmo
{
	GENERATED_BODY()
	int32 Magazine = 0;
	int32 Reserve = 0;
};

/** One hand of the modular character and the meshes it uses for the current weapon. */
USTRUCT()
struct FAshfallHandPart
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Part;
	UPROPERTY() TObjectPtr<UStaticMesh> Open;
	/** Left hand: support, magazine, charge. Right hand: grip. */
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Poses;
	FString Style;
	bool bRight = false;
};

/**
 * Firearms for the third person hero and for AI characters: equip, aim, fire with spread and recoil, reload, effects and HUD.
 * Keys: left mouse fire, right mouse aim, R reload, Q switch weapon, H holster / draw.
 * (Number keys are taken by the BPC_AnimTest debug component.)
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallWeaponComponent : public UActorComponent, public IAshfallAimStateInterface,
	public IAshfallThreatInfoInterface, public IAshfallWeaponHolderInterface
{
	GENERATED_BODY()

public:
	UAshfallWeaponComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual float GetViewAimAlpha_Implementation() const override { return Slot != INDEX_NONE ? AimAlpha : 0.f; }
	virtual bool IsVulnerable_Implementation() const override { return Slot == INDEX_NONE || IsReloading() || GetAmmo() <= 0; }
	virtual bool GetAimRay_Implementation(FVector& Origin, FVector& Direction) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons") TArray<TObjectPtr<UAshfallWeaponDefinition>> Loadout;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons") bool bStartArmed = true;
	/** Speed limits handed to the gait component (IAshfallGaitInterface) while aiming / shooting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|Movement") float AimMoveSpeed = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|Movement") float FireMoveSpeed = 225.f;
	/** How long the weapon stays up after a hip shot. Asking to run ends it at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|Movement") float StanceHoldAfterShot = 0.6f;
	/** How far the trigger finger bends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|Hands") float TriggerPullDegrees = 7.f;

	/** Cone multiplier; AI shooters miss more than the player with the same gun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|AI") float SpreadScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|AI") float DamageScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|AI") bool bInfiniteReserve = false;
	/** How far AI hearing picks up a shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|AI") float ShotNoiseRange = 4000.f;
	/** Degrees the upper body is thrown by a hit that does 30 damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons|Feedback") float FlinchStrength = 11.f;

	virtual void SetSlotWeapon_Implementation(int32 Index, UAshfallWeaponDefinition* Weapon, int32 Loaded, FName Caliber) override;
	virtual int32 GetSlotLoaded_Implementation(int32 Index) const override;

	/** The gun left the hand as a physics object (death). */
	UPROPERTY(BlueprintAssignable, Category = "Weapons") FAshfallOnWeaponDropped OnDropped;
	UFUNCTION(BlueprintPure, Category = "Weapons") int32 GetEquippedSlot() const { return Slot; }
	/** Draws the given slot, or the first one that holds a weapon. */
	UFUNCTION(BlueprintCallable, Category = "Weapons") void EquipAny(int32 Preferred);

	/** Lets go of the gun; it falls as a physics object. Called on death. */
	UFUNCTION(BlueprintCallable, Category = "Weapons") void DropWeapon();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void Equip(int32 Slot);
	UFUNCTION(BlueprintCallable, Category = "Weapons") void Holster();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void PressFire();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void ReleaseFire();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void PressAim();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void ReleaseAim();
	UFUNCTION(BlueprintCallable, Category = "Weapons") void Reload();

	UFUNCTION(BlueprintPure, Category = "Weapons") UAshfallWeaponDefinition* GetWeapon() const;
	UFUNCTION(BlueprintPure, Category = "Weapons") int32 GetAmmo() const;
	UFUNCTION(BlueprintPure, Category = "Weapons") int32 GetReserve() const;
	UFUNCTION(BlueprintPure, Category = "Weapons") bool IsReloading() const { return ReloadTime >= 0.f; }
	UFUNCTION(BlueprintPure, Category = "Weapons") bool IsAiming() const { return bAimHeld && Slot != INDEX_NONE; }

	float GetAimAlpha() const { return AimAlpha; }
	float GetArmedAlpha() const { return ArmedAlpha; }
	float GetHitMarkerAlpha() const { return FMath::Clamp(HitMarker / 0.18f, 0.f, 1.f); }
	float GetSpread() const;
	float GetSpreadRadiusPixels() const;
	float GetKillMarkerAlpha() const { return FMath::Clamp(KillMarker / 0.5f, 0.f, 1.f); }
	float GetShotAge() const { return ShotAge; }
	float GetReloadTime() const { return ReloadTime; }
	USkeletalMeshComponent* GetWeaponMesh() const { return WeaponMesh; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void SetupLocalPlayer();
	bool IsLocalPlayer() const;
	void PlayCue(USoundBase* Sound, float Volume = 1.f, float Pitch = 1.f,
		EAshfallSoundCategory Category = EAshfallSoundCategory::WeaponHandling) const;
	/** World geometry is traced precisely, bodies against their physics shapes (so a hit knows its bone). */
	bool TraceShot(FHitResult& Hit, const FVector& From, const FVector& To) const;
	UFUNCTION() void HandleOwnerDamaged(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleOwnerDeath(const FAshfallDamageInfo& Info);
	void BindInput(APlayerController* Controller);
	void SetArmedInput(bool bArmed);
	void SwitchWeapon();
	/** The inventory the reserve ammunition comes from, if any. */
	UActorComponent* AmmoSource() const;
	void ToggleHolster();

	void FireShot();
	void ShotEffects(bool bLast);
	void TickReload(float DeltaTime);
	void TickRecoil(float DeltaTime);
	void TickMovement();
	void InputAimStarted();
	void InputFireStarted();
	void ReleaseLostKeys();
	bool WantsToRun() const;
	void TickAnimation(float DeltaTime);
	void TickFlash(float DeltaTime);
	void CancelReload();
	void FindHands();
	void SetGripHands(const UAshfallWeaponDefinition* Definition);
	void TickHands();
	void SetMoveLimit(FName Source, float MaxSpeed);
	void TickTrigger(float DeltaTime);
	bool IsBusy() const;
	FTransform MagazineTransform(const FVector& WeaponOffset) const;

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> WeaponMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HandMagazine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FlashStar;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;
	UPROPERTY(Transient) TObjectPtr<AAshfallWeaponFX> FX;
	UPROPERTY(Transient) TObjectPtr<UAshfallCrosshairWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<UAshfallWeaponCameraModifier> Camera;
	UPROPERTY(Transient) TSubclassOf<UAnimInstance> UnarmedAnimClass;
	UPROPERTY(Transient) TArray<FAshfallHandPart> Hands;
	UPROPERTY(Transient) TArray<FAshfallAmmo> Ammo;
	UPROPERTY(Transient) TArray<FName> Calibers;
	mutable TWeakObjectPtr<UActorComponent> CachedAmmoSource;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TriggerFinger;
	/** Component that implements IAshfallGaitInterface, if the character has one. */
	UPROPERTY(Transient) TObjectPtr<UActorComponent> Gait;
	/** Component that implements IAshfallBodyLanguageInterface, if the character has one. */
	UPROPERTY(Transient) TObjectPtr<UActorComponent> BodyLanguage;
	/** Tells hostile AI that a bullet went by closely. */
	void ReportNearMisses(const FVector& From, const FVector& To, const AActor* Hit) const;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> SlotContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> ArmedContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FireAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> AimAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SwitchAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> HolsterAction;

	int32 Slot = INDEX_NONE;
	int32 LastSlot = 0;
	bool bFireHeld = false;
	bool bFireQueued = false;
	bool bAimHeld = false;
	bool bAimFromKey = false;
	bool bFireFromKey = false;
	bool bLocalReady = false;
	bool bStance = false;
	bool bSavedOrient = true;
	float SavedTurnRate = 500.f;

	float AimAlpha = 0.f;
	float ArmedAlpha = 0.f;
	float RaisedAlpha = 0.f;
	float RaiseHold = 0.f;
	float Cooldown = 0.f;
	float Bloom = 0.f;
	float ShotAge = 100.f;
	float EquipTime = 100.f;
	float ReloadTime = -1.f;
	float LastReloadTime = 0.f;
	bool bReloadEmpty = false;
	float Kick = 0.f;
	float KickVelocity = 0.f;
	float KickSide = 0.f;
	float TriggerAngle = 0.f;
	FVector2D Sway = FVector2D::ZeroVector;
	FRotator LastView = FRotator::ZeroRotator;
	float FlashTime = 1.f;
	float HitMarker = 0.f;

	FVector2D PendingRecoil = FVector2D::ZeroVector;   // x = yaw, y = pitch still to be applied
	float RecoilToReturn = 0.f;
	float LastControlPitch = 0.f;

	UPROPERTY(Transient) TObjectPtr<UBoxComponent> Dropped;
	FVector2D Flinch = FVector2D::ZeroVector;           // x = pitch, y = side, degrees
	FVector2D FlinchVelocity = FVector2D::ZeroVector;
	float KillMarker = 0.f;
	bool bDead = false;
};
