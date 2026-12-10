#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallLootTable.generated.h"

class UAshfallItemDefinition;

/** One possible find in a loot table. An entry without an item is "nothing found" and only takes weight. */
USTRUCT(BlueprintType)
struct ASHFALL_API FAshfallLootTableEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") TObjectPtr<UAshfallItemDefinition> Item = nullptr;
	/** Relative chance against the other entries. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0")) float Weight = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1")) int32 CountMin = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1")) int32 CountMax = 1;
};

/**
 * What a container holds when the world starts: it picks between MinRolls and MaxRolls times from the entries
 * (by weight). The server rolls once; the result replicates as the container content.
 */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallLootTable : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") TArray<FAshfallLootTableEntry> Entries;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0")) int32 MinRolls = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0")) int32 MaxRolls = 3;

	/** Server: appends the found stacks to Out. */
	void Roll(TArray<FAshfallItemStack>& Out) const;
};
