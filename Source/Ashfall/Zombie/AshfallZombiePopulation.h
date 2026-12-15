#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "AshfallZombiePopulation.generated.h"

class UAshfallZombieDefinition;
class UAshfallZombieSubsystem;
class UBoxComponent;

/** One kind of zombie living in an area. */
USTRUCT(BlueprintType)
struct FAshfallZombieMixEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") TObjectPtr<UAshfallZombieDefinition> Definition;
	/** How often this kind is picked compared to the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population", meta = (ClampMin = "0")) float Weight = 1.f;
};

/**
 * The zombies of one area, decided once per match: how many (MinZombies..MaxZombies), in small groups, at random places
 * far from where players start and preferably out of their sight. Until a player gets within MaterializeDistanceCm a
 * zombie is only a planned place. There is no refill, ever: a cleared area stays cleared, and a place a player has
 * reached before its zombie existed stays empty. Server only, not replicated: the zombies are.
 */
UCLASS()
class ASHFALL_API AAshfallZombiePopulation : public AActor
{
	GENERATED_BODY()

public:
	AAshfallZombiePopulation();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") TArray<FAshfallZombieMixEntry> Mix;
	/** Half the size of the area (cm). Zombies stand on the navmesh inside this box. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") FVector AreaHalfExtentCm = FVector(2000.f, 1500.f, 150.f);
	/** The match rolls a number between these two. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population", meta = (ClampMin = "0")) int32 MinZombies = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population", meta = (ClampMin = "0")) int32 MaxZombies = 12;
	/** Zombies stand alone or in groups of up to this many. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population", meta = (ClampMin = "1")) int32 MaxGroupSize = 3;
	/** How far the members of a group stand from its middle (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population", meta = (ClampMin = "0")) float GroupRadiusCm = 300.f;
	/** Nothing is planned or appears closer to a player or a player start than this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distance", meta = (ClampMin = "0")) float MinPlayerDistanceCm = 2500.f;
	/** A planned zombie becomes a real one when a player comes this close (cm). Large, so it happens far out of view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distance", meta = (ClampMin = "0")) float MaterializeDistanceCm = 12000.f;
	/** At most this many become real per update once the match runs, so no frame is long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distance", meta = (ClampMin = "1")) int32 MaxPerUpdate = 3;

	/** Server: called by the zombie subsystem a few times a second. */
	void ServerUpdate(const UAshfallZombieSubsystem& Subsystem, const TArray<APawn*>& Players);

	/** True once this match's zombies were decided. */
	bool IsPlanned() const { return bPlanned; }
	/** The places that are still planned (no zombie there yet), for saving. */
	void ExportPlan(TArray<FVector>& OutFloors, TArray<int32>& OutMixIndices) const;
	/** Server, loading a save: what was planned and not yet real. Replaces the planning; nothing is rolled again. */
	void ImportPlan(const TArray<FVector>& Floors, const TArray<int32>& MixIndices);
	/** Planned zombies that do not exist yet. */
	int32 NumPlanned() const { return Planned.Num(); }

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FPlannedZombie
	{
		FVector Floor;
		int32 MixIndex;
	};

	/** Shows the area in the editor, nothing else. */
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UBoxComponent> Area;

	void Plan(const TArray<APawn*>& Players);
	bool FindFloor(const FVector& Around, float Radius, FVector& OutFloor) const;
	int32 PickMixIndex() const;

	TArray<FPlannedZombie> Planned;
	TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Materialized;
	bool bPlanned = false;
	int32 PlanAttempts = 0;
};
