#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/AshfallHealthComponent.h"   // FAshfallDamageInfo for the death handler
#include "Player/AshfallInteractable.h"
#include "AshfallCharacter.generated.h"

class AAshfallPlayerState;
class UAshfallHealthComponent;
class UAshfallFirearmComponent;
class UAshfallMeleeComponent;
class UAshfallDownedComponent;
class UAshfallInventoryComponent;
class UAshfallSurvivalStatsComponent;
class UAshfallShoulderViewComponent;
class UAshfallBuildingComponent;
class UAshfallCraftingComponent;
class USpotLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnFocusedInteractableChanged, AActor*, NewFocus);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnFlashlightChanged, bool, bOn);

/**
 * The player body, replicated to everybody.
 *  - Movement: standard CharacterMovement (replicated, client predicted), own subclass for the body turn.
 *  - Camera: over the shoulder (UAshfallShoulderViewComponent, local only).
 *  - Head: follows the view for every player. The local view is known directly; for other players the server
 *    replicates a compressed view yaw (about 10x per second, only on change) and the engine already replicates pitch.
 *  - Flashlight: persistent state through ReplicatedUsing, never a multicast, so late joiners see the right state.
 *  - Interaction: local trace only for focus feedback; the use itself is a server RPC on the controller.
 */
UCLASS()
class ASHFALL_API AAshfallCharacter : public ACharacter, public IAshfallInteractable
{
	GENERATED_BODY()

public:
	AAshfallCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;

	// ---- Input entry points (called by the owning controller, local only) ----
	void SetSprintInput(bool bWantsSprint);
	void RequestToggleFlashlight();

	// ---- State ----
	UFUNCTION(BlueprintPure, Category = "Ashfall|Flashlight")
	bool IsFlashlightOn() const { return bFlashlightOn; }

	UFUNCTION(BlueprintPure, Category = "Ashfall|Interaction")
	AActor* GetFocusedInteractable() const { return FocusedInteractable.Get(); }
	/** What a player would use who looks from Start along Direction (unit vector): the usable thing closest to that ray that is in reach and in sight. */
	AActor* FindInteractionTarget(const FVector& Start, const FVector& Direction, TArray<FString>* DebugLog = nullptr) const;

	UFUNCTION(BlueprintPure, Category = "Ashfall|Interaction")
	float GetInteractionMaxDistance() const { return InteractionMaxDistance; }

	/** Down but not out (see UAshfallDownedComponent). Valid on every machine. */
	UFUNCTION(BlueprintPure, Category = "Ashfall|Life")
	bool IsDowned() const;

	UAshfallDownedComponent* GetDowned() const { return Downed; }

	// IAshfallInteractable: only a downed player is a target (hold to revive); the revive itself has its own RPCs
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override { return false; }
	virtual void Interact_Implementation(APawn* Interactor) override {}
	virtual FGameplayTag GetInteractionTag_Implementation() const override { return FGameplayTag(); }

	/** View rotation of this player, valid for local, server and remote copies. */
	UFUNCTION(BlueprintPure, Category = "Ashfall|Look")
	FRotator GetAimRotation() const;

	/** Current head offset relative to the body, degrees (smoothed, what is drawn). */
	UFUNCTION(BlueprintPure, Category = "Ashfall|Look")
	void GetHeadLook(float& OutYaw, float& OutPitch) const { OutYaw = SmoothHeadYaw; OutPitch = SmoothHeadPitch; }

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|Interaction")
	FAshfallOnFocusedInteractableChanged OnFocusedInteractableChanged;

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|Flashlight")
	FAshfallOnFlashlightChanged OnFlashlightChanged;

protected:
	// ---- Components ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallShoulderViewComponent> ShoulderView;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> Flashlight;

	/** Health (shared with weapons and enemies). Hunger, thirst and stamina live in SurvivalStats. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallHealthComponent> Health;

	/** Drawn weapon, aiming, firing and reloading; server authoritative. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallFirearmComponent> Firearm;

	/** Downed state, bleed-out and being revived; server authoritative. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallDownedComponent> Downed;

	/** Swinging the melee weapon of the Primary slot; server authoritative. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallMeleeComponent> Melee;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallSurvivalStatsComponent> SurvivalStats;

	/** Build mode and placing; server authoritative. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallBuildingComponent> Building;

	/** Makes things at a workbench; server authoritative. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallCraftingComponent> Crafting;

	/** What the player carries. Server owned, replicated to this player only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAshfallInventoryComponent> Inventory;

	// ---- Tuning: movement ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Movement", meta = (ClampMin = "0"))
	float WalkSpeed = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Movement", meta = (ClampMin = "0"))
	float SprintSpeed = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Movement", meta = (ClampMin = "0"))
	float JumpVelocity = 380.f;

	// ---- Tuning: head look ----
	/** The head cannot turn further than this away from the body (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look", meta = (ClampMin = "0", ClampMax = "120"))
	float HeadMaxYawDegrees = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look", meta = (ClampMin = "0", ClampMax = "80"))
	float HeadMaxPitchDegrees = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look", meta = (ClampMin = "0"))
	float HeadTurnInterpSpeed = 12.f;

	/** Share of the head turn done by the neck bone, the rest by the head bone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look", meta = (ClampMin = "0", ClampMax = "1"))
	float NeckShare = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look")
	FName NeckBoneName = TEXT("neck_01");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look")
	FName HeadBoneName = TEXT("head");

	/** Seconds between checks whether the view yaw must be sent to other players. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look|Network", meta = (ClampMin = "0.02"))
	float AimReplicationIntervalSeconds = 0.1f;

	/** The view yaw is only sent again after changing by more than this (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Look|Network", meta = (ClampMin = "0"))
	float AimReplicationThresholdDegrees = 1.5f;

	// ---- Tuning: interaction ----
	/** How far from the character the focus trace reaches (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Interaction", meta = (ClampMin = "0"))
	float InteractionRange = 250.f;

	/** How far (cm) from the view ray a usable thing may be and still be aimed at. The one closest to the ray wins; a ray through it counts as 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Interaction", meta = (ClampMin = "0"))
	float InteractionAimRadius = 35.f;

	/** While sprinting, the AI hears a step this often (seconds). Range and loudness: Noise.Footstep.Sprint in the noise profile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Noise", meta = (ClampMin = "0.1"))
	float SprintNoiseIntervalSeconds = 0.4f;

	/** The server rejects interactions beyond this distance (cm): range plus a tolerance for lag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Interaction", meta = (ClampMin = "0"))
	float InteractionMaxDistance = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Interaction", meta = (ClampMin = "0.02"))
	float InteractionTraceIntervalSeconds = 0.1f;

	// ---- Tuning: flashlight (light budget: no shadows by default) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightIntensity = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightAttenuationRadius = 2200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightInnerConeDegrees = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightOuterConeDegrees = 32.f;

	/** Warm light against the cold environment. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	FLinearColor FlashlightColor = FLinearColor(1.f, 0.82f, 0.58f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	bool bFlashlightCastShadows = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightMaxDrawDistance = 4500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	float FlashlightMaxDistanceFadeRange = 800.f;

	/** Position of the light relative to the capsule. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Flashlight")
	FVector FlashlightOffset = FVector(25.f, 18.f, 55.f);

	// ---- Replicated state ----
	UPROPERTY(ReplicatedUsing = OnRep_FlashlightOn)
	bool bFlashlightOn = false;

	/** View yaw for the other players' copies of this character (not sent to the owner, who knows it). */
	UPROPERTY(Replicated)
	uint16 ReplicatedAimYaw = 0;

	UFUNCTION()
	void OnRep_FlashlightOn();

	UFUNCTION(Server, Reliable)
	void Server_SetFlashlight(bool bOn);

	UFUNCTION(Server, Reliable)
	void Server_SetSprinting(bool bSprint);

private:
	void ApplyFlashlightState();
	void ApplyFlashlightTuning();
	void ApplySpeed(bool bSprint);
	/** Server timer: tells the AI about the steps of a sprinting player. */
	void EmitSprintNoise();
	/** The light only works with a flashlight item in a hand slot. */
	bool HasFlashlightEquipped() const;
	UFUNCTION() void HandleInventoryChanged();
	/** Server: a dead player leaves a bag with everything they carried. */
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleExhaustedChanged();

	void StartLocalTimers();
	void StopLocalTimers();
	void UpdateInteractionFocus();
	void SetFocusedInteractable(AActor* NewFocus);
	void UpdateReplicatedAim();

	void RebuildHeadBones();
	void OnBoneTransformsFinalized();
	void RotateBoneSubtree(TArray<FTransform>& ComponentSpace, int32 BoneIndex, const TArray<int32>& Subtree,
		float Yaw, float Pitch) const;

	TWeakObjectPtr<AActor> FocusedInteractable;
	FTimerHandle InteractionTimer;
	FTimerHandle SprintNoiseTimer;
	FTimerHandle AimReplicationTimer;
	FDelegateHandle BoneFinalizedHandle;

	int32 NeckBoneIndex = INDEX_NONE;
	int32 HeadBoneIndex = INDEX_NONE;
	TArray<int32> NeckSubtree;
	TArray<int32> HeadSubtree;
	float SmoothHeadYaw = 0.f;
	float SmoothHeadPitch = 0.f;
	bool bSprintRequested = false;
};
