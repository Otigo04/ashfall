#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Survival/AshfallVitalsSettings.h"
#include "AshfallSurvivalStatsComponent.generated.h"

class UAshfallHealthComponent;
class UAshfallMoodleWidget;
class UAshfallInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAshfallOnVitalsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAshfallOnExhaustedChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAshfallOnCapacityChanged);

/**
 * Stamina, hunger and thirst of one player. Health stays in UAshfallHealthComponent next to it.
 *
 * Authority: only the server changes values, on a timer (no tick). The three values replicate to the owner only,
 * other players have no need for them. Hunger and thirst are needs (0 fine, 100 worst). The player never sees the
 * numbers: the HUD shows moodles from UAshfallVitalsSettings. No GAS, see CLAUDE.md section 0.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallSurvivalStatsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallSurvivalStatsComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Reading (owner client and server) ----
	UFUNCTION(BlueprintPure, Category = "Survival") float GetHunger() const { return Hunger; }
	UFUNCTION(BlueprintPure, Category = "Survival") float GetThirst() const { return Thirst; }
	UFUNCTION(BlueprintPure, Category = "Survival") float GetStamina() const { return Stamina; }
	UFUNCTION(BlueprintPure, Category = "Survival") float GetMaxStamina() const;
	UFUNCTION(BlueprintPure, Category = "Survival") bool IsExhausted() const { return bExhausted; }
	/** False while stamina is empty and has not recovered to the resume share yet. */
	UFUNCTION(BlueprintPure, Category = "Survival") bool CanSprint() const;

	// ---- Carrying: the weight of the inventory against the capacity ----
	/** Kg carried without disadvantage: the project setting plus the bonus (strength, later). */
	UFUNCTION(BlueprintPure, Category = "Survival") float GetCarryCapacityKg() const;
	/** 0 within the capacity, 1 when capacity plus the overload range is reached. */
	UFUNCTION(BlueprintPure, Category = "Survival") float GetBurdenSeverity() const;
	/** Factor for walk and sprint speed (1 = unburdened). */
	UFUNCTION(BlueprintPure, Category = "Survival") float GetBurdenSpeedFactor() const;
	/** The burden moodle. False when the load is within the capacity. */
	bool GetBurdenMoodle(FAshfallMoodleTier& OutTier) const;
	/** Server: raises the capacity, for example with strength. Replicated to the owner. */
	void SetCarryCapacityBonus(float BonusKg);

	/** 0 (fine) to 1 (worst) for one stat. Health comes from the health component. */
	UFUNCTION(BlueprintPure, Category = "Survival") float GetSeverity(EAshfallItemStat Stat) const;
	/** The moodle to show for a stat. False when the player is fine. */
	bool GetMoodle(EAshfallItemStat Stat, FAshfallMoodleTier& OutTier) const;

	// ---- Server only ----
	/** The owning player holds the sprint key. Stamina is only drained while the character really moves. */
	void SetSprintWanted(bool bWanted);
	/** Takes Amount of stamina for an action (a melee swing). False, and nothing taken, if the player is exhausted or has none left. */
	bool TrySpendStamina(float Amount);
	/** Applies Effects of one piece of the item to health, hunger, thirst and stamina. Does not remove the item. */
	bool ApplyItemEffects(const UAshfallItemDefinition* Item);
	void DebugSetVital(EAshfallItemStat Stat, float Value);
	/** Server (loading a save): sets the needs and the stamina. */
	void RestoreVitals(float NewHunger, float NewThirst, float NewStamina);

	// ---- Local HUD (owning player only) ----
	void StartLocalHUD();
	void StopLocalHUD();

	/** Fires on the server after each update and on the owner when a value arrives. */
	UPROPERTY(BlueprintAssignable, Category = "Survival") FAshfallOnVitalsChanged OnVitalsChanged;
	/** Stamina ran dry, or has recovered enough to sprint again. */
	UPROPERTY(BlueprintAssignable, Category = "Survival") FAshfallOnExhaustedChanged OnExhaustedChanged;
	/** The carry capacity changed (server: when it is set, owner: when the value arrives). */
	UPROPERTY(BlueprintAssignable, Category = "Survival") FAshfallOnCapacityChanged OnCapacityChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void TickVitals();
	void SetExhausted(bool bNew);
	float GetRegenFactor() const;

	UFUNCTION() void OnRep_Vitals();
	UFUNCTION() void OnRep_Exhausted();
	UFUNCTION() void OnRep_CarryBonus();

	UPROPERTY(ReplicatedUsing = OnRep_Vitals) float Hunger = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Vitals) float Thirst = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Vitals) float Stamina = 100.f;
	UPROPERTY(ReplicatedUsing = OnRep_Exhausted) bool bExhausted = false;

	/** Added to the capacity from the settings. Server sets it, the owner reads it. */
	UPROPERTY(ReplicatedUsing = OnRep_CarryBonus) float CarryCapacityBonusKg = 0.f;

	UPROPERTY(Transient) TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(Transient) TObjectPtr<UAshfallInventoryComponent> Inventory;
	UPROPERTY(Transient) TObjectPtr<UAshfallMoodleWidget> Widget;

	FTimerHandle VitalsTimer;
	double LastTickTime = 0.0;
	float SecondsSinceSprint = 0.f;
	float StarvationDamage = 0.f;
	float DehydrationDamage = 0.f;
	bool bSprintWanted = false;
};
