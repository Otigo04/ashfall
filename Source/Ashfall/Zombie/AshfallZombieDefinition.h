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

	/** Speed while going to look at a noise or searching (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Movement", meta = (ClampMin = "0")) float InvestigateSpeed = 150.f;

	// ---- senses
	/** How far it sees a player (cm). The cone and the line of sight must both be free. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Senses", meta = (ClampMin = "0")) float SightRangeCm = 1500.f;
	/** Half the width of the view cone in degrees (45 = a 90 degree cone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Senses", meta = (ClampMin = "0", ClampMax = "180")) float SightHalfAngleDeg = 45.f;
	/** A player this close is noticed without sight (cm), also from behind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Senses", meta = (ClampMin = "0")) float NoticeRadiusCm = 250.f;
	/** Upper limit for the hearing sense (cm); the range of each noise (DA_NoiseProfile) is what counts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Senses", meta = (ClampMin = "0")) float HearingRangeCm = 6000.f;
	/** Noises quieter than this are ignored (the profile's loudness, 1 = normal). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Senses", meta = (ClampMin = "0")) float HearingMinLoudness = 0.f;

	// ---- behaviour
	/** Seconds without seeing the target until it starts to search. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float LoseTargetSeconds = 3.f;
	/** Seconds spent searching the last known place before giving up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float SearchSeconds = 8.f;
	/** Seconds it stays where a noise came from before going back to wander. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float InvestigateWaitSeconds = 4.f;
	/** Wandering stays this close to where it started (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float WanderRadiusCm = 700.f;
	/** Pause between two wander steps (min, max seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour") FVector2D WanderPauseSeconds = FVector2D(3.f, 9.f);
	/** How close the chase brings it to the target (cm); the attack in M5c starts from here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float ChaseStopDistanceCm = 90.f;

	/** 0 = a heavy hit stops it for the full time of the weapon, 1 = it ignores stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0", ClampMax = "1")) float StaggerResistance = 0.f;
};
