#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Inventory/AshfallItemDefinition.h"
#include "AshfallVitalsSettings.generated.h"

class UTexture2D;

/**
 * One step of a moodle. The player never sees numbers, only the label (and icon) of the highest step whose
 * Severity has been reached. Severity runs from 0 (fine) to 1 (worst): hunger 0.4 means "40 % of the way to starving".
 */
USTRUCT(BlueprintType)
struct ASHFALL_API FAshfallMoodleTier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Moodle", meta = (ClampMin = "0", ClampMax = "1")) float Severity = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Moodle") FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Moodle") TSoftObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Moodle") FLinearColor Color = FLinearColor(0.85f, 0.75f, 0.35f);
};

/**
 * All tuning for the survival vitals (Project Settings > Game > Ashfall Vitals). Global on purpose: every player
 * lives by the same rules, and the host scales them with the world rate in the game state.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Vitals"))
class ASHFALL_API UAshfallVitalsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAshfallVitalsSettings();

	static const UAshfallVitalsSettings* Get() { return GetDefault<UAshfallVitalsSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** The tier shown for a stat at this severity, or nullptr when the player is fine. */
	const FAshfallMoodleTier* FindTier(EAshfallItemStat Stat, float Severity) const;
	/** The burden moodle tier for this severity (0 = within capacity, 1 = fully overloaded), or nullptr. */
	const FAshfallMoodleTier* FindBurdenTier(float Severity) const;

	// ---- Timing ----
	/** How often the server updates hunger, thirst and stamina (a timer, not tick). */
	UPROPERTY(Config, EditAnywhere, Category = "Timing", meta = (ClampMin = "0.1")) float VitalsTickSeconds = 0.5f;

	// ---- Hunger and thirst: needs from 0 (fine) to 100 (worst) ----
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0", ClampMax = "100")) float StartHunger = 10.f;
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0", ClampMax = "100")) float StartThirst = 10.f;
	/** Real minutes from 0 to 100 without eating. */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "1")) float HungerMinutesToMax = 120.f;
	/** Real minutes from 0 to 100 without drinking. */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "1")) float ThirstMinutesToMax = 75.f;
	/** Health lost per second while hunger is at 100. */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0")) float StarvationDamagePerSecond = 0.35f;
	/** Health lost per second while thirst is at 100. */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0")) float DehydrationDamagePerSecond = 0.7f;
	/** Above this severity (hunger or thirst) stamina recovers more slowly. */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0", ClampMax = "1")) float RegenPenaltyStartSeverity = 0.6f;
	/** Regeneration factor at severity 1 (it falls linearly from 1 at the start severity). */
	UPROPERTY(Config, EditAnywhere, Category = "Hunger and Thirst", meta = (ClampMin = "0", ClampMax = "1")) float MinRegenFactor = 0.4f;

	// ---- Stamina ----
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "1")) float MaxStamina = 100.f;
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "0")) float SprintDrainPerSecond = 14.f;
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "0")) float RegenPerSecond = 18.f;
	/** Seconds after sprinting before stamina starts to come back. */
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "0")) float RegenDelaySeconds = 1.2f;
	/** After running dry the player can sprint again once this share of stamina is back. */
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "0", ClampMax = "1")) float SprintResumeShare = 0.25f;
	/** Sprint only costs stamina while the character moves faster than this (cm/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Stamina", meta = (ClampMin = "0")) float SprintMinSpeed = 150.f;

	// ---- Carrying ----
	/** Weight in kg a player carries without any disadvantage. Strength raises this later (see the stats component). */
	UPROPERTY(Config, EditAnywhere, Category = "Carrying", meta = (ClampMin = "1")) float CarryCapacityKg = 25.f;
	/** Kg above the capacity until the burden is at its worst (burden severity 1). */
	UPROPERTY(Config, EditAnywhere, Category = "Carrying", meta = (ClampMin = "0.1")) float OverloadRangeKg = 15.f;
	/** Walk and sprint speed factor at full burden (it falls linearly from 1 at the capacity). */
	UPROPERTY(Config, EditAnywhere, Category = "Carrying", meta = (ClampMin = "0.1", ClampMax = "1")) float OverloadMinSpeedFactor = 0.55f;
	/** Stamina regeneration factor at full burden (it falls linearly from 1 at the capacity). */
	UPROPERTY(Config, EditAnywhere, Category = "Carrying", meta = (ClampMin = "0", ClampMax = "1")) float OverloadMinRegenFactor = 0.4f;
	/** At full burden the player can no longer sprint. */
	UPROPERTY(Config, EditAnywhere, Category = "Carrying") bool bBlockSprintWhenFullyOverloaded = true;

	// ---- Moodles ----
	UPROPERTY(Config, EditAnywhere, Category = "Moodles") TArray<FAshfallMoodleTier> HealthTiers;
	UPROPERTY(Config, EditAnywhere, Category = "Moodles") TArray<FAshfallMoodleTier> HungerTiers;
	UPROPERTY(Config, EditAnywhere, Category = "Moodles") TArray<FAshfallMoodleTier> ThirstTiers;
	UPROPERTY(Config, EditAnywhere, Category = "Moodles") TArray<FAshfallMoodleTier> StaminaTiers;
	/** Severity here is the burden: 0 = within the capacity, 1 = capacity plus the overload range. */
	UPROPERTY(Config, EditAnywhere, Category = "Moodles") TArray<FAshfallMoodleTier> BurdenTiers;
};
