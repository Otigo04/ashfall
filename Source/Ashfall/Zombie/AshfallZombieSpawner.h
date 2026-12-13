#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "AshfallZombieSpawner.generated.h"

class UAshfallZombieDefinition;
class UAshfallZombieSubsystem;
class USphereComponent;

/** One kind of zombie a spawner can produce. */
USTRUCT(BlueprintType)
struct FAshfallZombieSpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawn") TObjectPtr<UAshfallZombieDefinition> Definition;
	/** How often this kind is picked compared to the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawn", meta = (ClampMin = "0")) float Weight = 1.f;
};

/**
 * Placed in a level where zombies live. Once a player comes within ActivationDistanceCm it puts its zombies on the
 * navmesh around it, never close to a player and (by default) never where one could watch them appear. Server only,
 * not replicated: the zombies are.
 */
UCLASS()
class ASHFALL_API AAshfallZombieSpawner : public AActor
{
	GENERATED_BODY()

public:
	AAshfallZombieSpawner();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner") TArray<FAshfallZombieSpawnEntry> Spawns;
	/** How many zombies live here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0")) int32 Count = 4;
	/** They appear within this distance of the spawner (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0")) float SpawnRadiusCm = 500.f;
	/** A player this close sets the spawner off (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0")) float ActivationDistanceCm = 3000.f;
	/** Nothing appears closer to a player than this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0")) float MinPlayerDistanceCm = 1200.f;
	/** Only appear where no player has a line of sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner") bool bOnlyOutOfSight = true;
	/** 0 = a cleared place stays cleared. Otherwise a killed zombie is replaced after this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0")) float RespawnSeconds = 0.f;
	/** At most this many per update, so a big group does not cost one long frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "1")) int32 MaxPerUpdate = 2;

	/** Server: called by the zombie subsystem a few times a second. */
	void ServerUpdate(const UAshfallZombieSubsystem& Subsystem, const TArray<APawn*>& Players);

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** Shows the spawn radius in the editor, nothing else. */
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USphereComponent> Radius;

	bool TrySpawnOne(const TArray<APawn*>& Players);
	bool IsSpotAllowed(const FVector& Floor, const TArray<APawn*>& Players) const;
	UAshfallZombieDefinition* PickDefinition() const;

	TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Mine;
	int32 SpawnedTotal = 0;
	int32 AliveLastUpdate = 0;
	double NextRespawnTime = 0.0;
};
