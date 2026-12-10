#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallCombatSettings.generated.h"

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
};
