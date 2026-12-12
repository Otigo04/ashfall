#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AI/AshfallEnemyDefinition.h"
#include "AshfallZombieDefinition.generated.h"

class UMaterialInterface;

/** Everything that makes one kind of zombie: look, toughness, tempo (DA_Zombie_*). Senses and attack values follow in M5b/M5c. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallZombieDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") FText DisplayName;

	/** Rigid parts that hang on the bones of the hidden mannequin (same modular look as the human enemies). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Look") TArray<FAshfallBodyPart> Parts;
	/** Replaces the material of every part (grey, sick skin). Null keeps the part materials. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Look") TObjectPtr<UMaterialInterface> BodyMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Health", meta = (ClampMin = "1")) float MaxHealth = 100.f;
	/** Seconds the corpse stays before it is removed. 0 = forever. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Health", meta = (ClampMin = "0")) float CorpseLifeSeconds = 60.f;

	/** Speed while wandering or standing around (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Movement", meta = (ClampMin = "0")) float WalkSpeed = 90.f;
	/** Speed while hunting a player (cm/s). The player walks at 250. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Movement", meta = (ClampMin = "0")) float ChaseSpeed = 220.f;

	/** 0 = a heavy hit stops it for the full time of the weapon, 1 = it ignores stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0", ClampMax = "1")) float StaggerResistance = 0.f;
};
