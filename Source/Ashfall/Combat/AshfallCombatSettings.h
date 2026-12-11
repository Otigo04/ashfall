#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallCombatSettings.generated.h"

class UAshfallNoiseProfile;

/**
 * All tuning for combat that is the same for every player (Project Settings > Game > Ashfall Combat).
 * Global on purpose: the host's rules apply to everyone, nothing here is replicated.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Combat"))
class ASHFALL_API UAshfallCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAshfallCombatSettings* Get() { return GetDefault<UAshfallCombatSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Share of the damage that a player does to a team mate: 0 = none, 1 = full. Only for health components that use the friendly fire rules. */
	UPROPERTY(Config, EditAnywhere, Category = "Friendly Fire", meta = (ClampMin = "0", ClampMax = "1"))
	float FriendlyFireScale = 0.5f;

	// ---- Firearms (server rules for every shot)
	/** A shot flies this far (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Firearms", meta = (ClampMin = "100"))
	float MaxShotRangeCm = 20000.f;

	/** The server refuses a shot whose start (the player's camera) is farther than this from the player's body (cm). Covers the over-the-shoulder camera and lag. */
	UPROPERTY(Config, EditAnywhere, Category = "Firearms", meta = (ClampMin = "0"))
	float MaxShotOriginErrorCm = 700.f;

	/** Shots closer together than this share of the weapon's fire interval are refused (allows for network jitter). */
	UPROPERTY(Config, EditAnywhere, Category = "Firearms", meta = (ClampMin = "0", ClampMax = "1"))
	float FireIntervalTolerance = 0.85f;

	/** Ground speed (cm/s) at which a weapon's "move spread" is fully added to the shot cone. */
	UPROPERTY(Config, EditAnywhere, Category = "Firearms", meta = (ClampMin = "1"))
	float FullMoveSpreadSpeed = 300.f;

	// ---- Downed, revive, death (players)
	/** At 0 health a player goes down (and can be revived) instead of dying, as long as a team mate is up. Off = death at once. */
	UPROPERTY(Config, EditAnywhere, Category = "Downed", meta = (ClampMin = "0"))
	bool bAllowDowned = true;

	/** Seconds a downed player lasts without help. */
	UPROPERTY(Config, EditAnywhere, Category = "Downed", meta = (ClampMin = "1"))
	float BleedOutSeconds = 60.f;

	/** Health a downed player has (kept above 0 so the body is not "dead"). Nothing hurts a downed player. */
	UPROPERTY(Config, EditAnywhere, Category = "Downed", meta = (ClampMin = "1"))
	float DownedHealth = 1.f;

	/** Crawl speed of a downed player (cm/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Downed", meta = (ClampMin = "0"))
	float DownedMoveSpeed = 70.f;

	/** How long a helper has to hold the key. */
	UPROPERTY(Config, EditAnywhere, Category = "Revive", meta = (ClampMin = "0.5"))
	float ReviveSeconds = 6.f;

	/** Share of the maximum health a revived player gets back. */
	UPROPERTY(Config, EditAnywhere, Category = "Revive", meta = (ClampMin = "0.01", ClampMax = "1"))
	float ReviveHealthShare = 0.3f;

	/** The helper uses up one medical item (Item.Consumable.Medical) from the bag. Without one the revive is refused. */
	UPROPERTY(Config, EditAnywhere, Category = "Revive")
	bool bReviveConsumesMedical = true;

	/** The helper must stay this close (cm) while reviving. */
	UPROPERTY(Config, EditAnywhere, Category = "Revive", meta = (ClampMin = "50"))
	float ReviveMaxDistanceCm = 220.f;

	/** A dead player comes back at the start (without gear) after this many seconds, unless the whole group is down or dead. */
	UPROPERTY(Config, EditAnywhere, Category = "Death", meta = (ClampMin = "1"))
	float RespawnSeconds = 60.f;

	// ---- Melee
	/** A swing that starts this early (seconds) before the previous one has finished is still accepted (network jitter). */
	UPROPERTY(Config, EditAnywhere, Category = "Melee", meta = (ClampMin = "0"))
	float MeleeSwingToleranceSeconds = 0.15f;

	// ---- Noise (what AI can hear)
	/** Table of noise kinds: range and loudness per Noise.* tag (DA_NoiseProfile). */
	UPROPERTY(Config, EditAnywhere, Category = "Noise")
	TSoftObjectPtr<UAshfallNoiseProfile> NoiseProfile;

	/** Range used when the profile has no entry for a noise (cm). The log warns when this happens. */
	UPROPERTY(Config, EditAnywhere, Category = "Noise", meta = (ClampMin = "0"))
	float FallbackNoiseRangeCm = 1500.f;
};
