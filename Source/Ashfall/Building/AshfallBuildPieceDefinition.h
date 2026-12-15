#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Building/AshfallBreakable.h"
#include "AshfallBuildPieceDefinition.generated.h"

class UAshfallItemDefinition;
class UStaticMesh;

/** How much of one item a piece costs. */
USTRUCT(BlueprintType)
struct FAshfallBuildCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost") TObjectPtr<UAshfallItemDefinition> Item;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost", meta = (ClampMin = "1")) int32 Count = 1;
};

/** Everything about one kind of thing a player can build (DA_BuildPiece_*). A new piece is a new data asset. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallBuildPieceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") FText DisplayName;
	/** Its origin is the middle of the underside; it needs simple collision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TObjectPtr<UStaticMesh> Mesh;
	/** Taken from the builder's bag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TArray<FAshfallBuildCost> Cost;
	/** The builder has to carry an item with this tag (bag or hands). Empty = bare hands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece", meta = (Categories = "Item")) FGameplayTag ToolTag;
	/** Points in mesh space where another piece can join: a new piece moves so that one of its points meets one here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TArray<FVector> SnapPointsCm;
	/** Whether the camera is pushed in by it. Off for low pieces one looks over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") bool bBlocksCamera = false;
	/** Hit points; zombies that find it in their way beat it down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Durability", meta = (ClampMin = "1")) float MaxHealth = 200.f;
	/** Sounds, splinters and where a zombie stands when it hits the piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Durability") FAshfallBreakProfile Break;
};
