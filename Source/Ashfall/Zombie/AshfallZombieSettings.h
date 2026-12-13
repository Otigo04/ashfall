#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallZombieSettings.generated.h"

/**
 * Rules for the zombies of a world as a whole (Project Settings > Game > Ashfall Zombies). Server only, the host's
 * values count. What makes one kind of zombie is in its UAshfallZombieDefinition.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Zombies"))
class ASHFALL_API UAshfallZombieSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAshfallZombieSettings* Get() { return GetDefault<UAshfallZombieSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** A zombie farther than this from every player falls asleep (cm): no AI, movement, animation or network updates. */
	UPROPERTY(Config, EditAnywhere, Category = "Sleep", meta = (ClampMin = "0"))
	float SleepDistanceCm = 7000.f;

	/** A sleeping zombie wakes when a player comes this close (cm). Smaller than the sleep distance, and farther than a gunshot carries. */
	UPROPERTY(Config, EditAnywhere, Category = "Sleep", meta = (ClampMin = "0"))
	float WakeDistanceCm = 6000.f;

	/** Seconds between two looks at sleep distances and planned zombies. */
	UPROPERTY(Config, EditAnywhere, Category = "Sleep", meta = (ClampMin = "0.1"))
	float UpdateIntervalSeconds = 0.5f;

	/** Planned zombies wait while this many are alive in the world. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawning", meta = (ClampMin = "0"))
	int32 MaxAliveZombies = 60;
};
