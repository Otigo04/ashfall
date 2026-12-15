#pragma once

#include "CoreMinimal.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshfallRecipe.generated.h"

class UAshfallItemDefinition;

/** What can be made from what (DA_Recipe_*). Recipes are listed in Project Settings > Game > Ashfall Crafting. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallRecipe : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe", meta = (MultiLine = "true")) FText Description;

	/** What is used up when the work is done. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe") TArray<FAshfallBuildCost> Inputs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe") TObjectPtr<UAshfallItemDefinition> OutputItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe", meta = (ClampMin = "1")) int32 OutputCount = 1;

	/** How long the work takes (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe", meta = (ClampMin = "0.5")) float CraftSeconds = 4.f;
	/** A built station of this kind has to be near (Station.Workbench ...). Empty = can be made anywhere. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe") FGameplayTag StationTag;
	/** An item with this tag has to be carried (not used up), e.g. the hammer. Empty = bare hands. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe") FGameplayTag ToolTag;
};
