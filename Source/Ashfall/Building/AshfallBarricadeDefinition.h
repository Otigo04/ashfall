#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Building/AshfallBreakable.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "AshfallBarricadeDefinition.generated.h"

class UStaticMesh;

/**
 * How one kind of opening (a door, a window) is boarded up (DA_Barricade_*): what each layer looks like and costs, how
 * long the work takes, how loud it is. A new kind of opening is a new data asset, no code.
 */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallBarricadeDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade") FText DisplayName;

	/**
	 * One mesh per layer, innermost first; the number of entries is the number of layers (at most 3). The origin of
	 * each mesh is the origin of the slot (middle of the underside of the opening), so all layers line up.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade") TArray<TObjectPtr<UStaticMesh>> LayerMeshes;

	/** Taken from the bag for each layer when its work is done. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade") TArray<FAshfallBuildCost> CostPerLayer;

	/** The worker has to carry an item with this tag (bag or hands). Empty = bare hands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade", meta = (Categories = "Item")) FGameplayTag ToolTag;

	/** Seconds the work on one new layer takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Work", meta = (ClampMin = "0.1")) float SecondsToBoardUp = 4.f;

	/** Seconds the work to take one layer down takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Work", meta = (ClampMin = "0.1")) float SecondsToTearDown = 2.5f;

	/** How much of the cost of a layer comes back when it is torn down (0 to 1, rounded down per item). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Work", meta = (ClampMin = "0", ClampMax = "1")) float RefundFraction = 0.5f;

	/** The worker may not move farther than this from where the work began, else it stops (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Work", meta = (ClampMin = "50")) float MaxWorkerDriftCm = 120.f;

	/** The worker may not be farther than this from the slot while working (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Work", meta = (ClampMin = "50")) float MaxWorkerDistanceCm = 320.f;

	/** Noise.* tag of the hammering. Empty = Noise.Hammer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Noise", meta = (Categories = "Noise")) FGameplayTag NoiseKind;

	/** Seconds between two blows of the hammer (each is a noise event). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Noise", meta = (ClampMin = "0.2")) float SecondsBetweenBlows = 1.2f;

	/** Hit points of each layer. Zombies beat the outer layer down first; a new layer starts with all of them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Durability", meta = (ClampMin = "1")) float HealthPerLayer = 150.f;

	/** When all layers are built, zombies cannot break the barricade at all; only a player can tear it down. Fewer layers can still be beaten down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Durability") bool bFullBarricadeHoldsAgainstZombies = true;

	/** Sounds, splinters and where a zombie stands when it hits the boards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Barricade|Durability") FAshfallBreakProfile Break;
};
