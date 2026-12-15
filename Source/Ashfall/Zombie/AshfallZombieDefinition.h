#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AI/AshfallEnemyDefinition.h"
#include "AshfallZombieDefinition.generated.h"

class UMaterialInterface;

/** Everything that makes one kind of zombie: look, toughness, tempo, senses, behaviour and attack (DA_Zombie_*). */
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
	/** How close the chase brings it to the target (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Behaviour", meta = (ClampMin = "0")) float ChaseStopDistanceCm = 90.f;

	// ---- group
	/** A chasing zombie draws the others within this distance to the spot (cm). 0 = never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Group", meta = (ClampMin = "0")) float AlertRadiusCm = 900.f;
	/** Seconds between starting a chase and the others noticing it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Group", meta = (ClampMin = "0")) float AlertDelaySeconds = 0.6f;
	/** Seconds between two alerts while the chase goes on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Group", meta = (ClampMin = "0.5")) float AlertIntervalSeconds = 4.f;

	// ---- attack
	/** It starts a swing when the target is this close (cm, centre to centre). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackRangeCm = 140.f;
	/** The hit lands only if the target is still this close (cm): stepping back during the wind-up avoids it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackHitRangeCm = 175.f;
	/** ... and still in front of it, within this many degrees to each side: stepping aside avoids it too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0", ClampMax = "180")) float AttackHalfAngleDeg = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackDamage = 15.f;
	/** Seconds the arms go up before the hit: the warning the player gets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0.1")) float AttackWindupSeconds = 0.7f;
	/** Seconds after the hit before it can move again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackRecoverSeconds = 1.f;
	/** Extra pause after the recovery before the next swing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackPauseSeconds = 0.3f;
	/** How fast it can turn after the target while the arms are up (degrees per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float AttackTurnRateDeg = 90.f;

	// ---- breaching
	/** Damage of one swing against boarded-up openings and built pieces. 0 = it never beats things down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Breach", meta = (ClampMin = "0")) float StructureDamage = 15.f;
	/** Only things this close (cm) are beaten down; farther ones are not seen as in the way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Breach", meta = (ClampMin = "0")) float BreachSearchRadiusCm = 700.f;
	/** It swings when this close to the thing (cm, floor distance to its nearest point). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Breach", meta = (ClampMin = "0")) float BreachReachCm = 160.f;
	/** Seconds after which it gives up on one thing and goes back to what it did. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Breach", meta = (ClampMin = "1")) float BreachGiveUpSeconds = 120.f;
	/** While it beats something down it keeps hunting a victim that stays within this distance (cm), seen or not. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Breach", meta = (ClampMin = "0")) float BreachHoldRangeCm = 1200.f;

	/** 0 = a heavy hit stops it for the full time of the weapon, 1 = it ignores stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0", ClampMax = "1")) float StaggerResistance = 0.f;
	/** Seconds after a stagger during which it cannot be staggered again, so a weapon cannot lock it for good. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie|Combat", meta = (ClampMin = "0")) float StaggerImmunitySeconds = 1.5f;
};
