#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallCraftingSettings.generated.h"

class UAshfallRecipe;

/** What can be made and the rules of working (Project Settings > Game > Ashfall Crafting). The host's values count. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Crafting"))
class ASHFALL_API UAshfallCraftingSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAshfallCraftingSettings* Get() { return GetDefault<UAshfallCraftingSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Every recipe the game knows, in the order of the menu. There are no unlocks yet. */
	UPROPERTY(Config, EditAnywhere, Category = "Recipes")
	TArray<TSoftObjectPtr<UAshfallRecipe>> Recipes;

	/** The player has to stay this close to the station while working (cm, from the station's nearest point). */
	UPROPERTY(Config, EditAnywhere, Category = "Rules", meta = (ClampMin = "50"))
	float StationReachCm = 350.f;

	/** While working a hammering noise goes out this often (seconds); 0 = silent. Zombies hear it. */
	UPROPERTY(Config, EditAnywhere, Category = "Rules", meta = (ClampMin = "0"))
	float NoiseIntervalSeconds = 1.5f;
};
