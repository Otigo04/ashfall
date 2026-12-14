#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

struct FAshfallBuildCost;
class UAshfallItemDefinition;

/** What a builder carries: tools and material in the bag. Shared by everything that costs material (pieces, barricades). */
namespace AshfallBuildSupplies
{
	/** How many of Item the actor carries in its bag. Valid on the server and for the owning player. */
	int32 CountCarried(const AActor* Builder, const UAshfallItemDefinition* Item);

	/** True if Tool is empty (bare hands), or the actor holds an item with that tag in hands or bag. */
	bool CarriesTool(const AActor* Builder, const FGameplayTag& Tool);

	/** The first cost entry the builder cannot pay, or null if all can be paid. */
	const FAshfallBuildCost* FindMissing(const AActor* Builder, const TArray<FAshfallBuildCost>& Cost);

	/** Server: takes the cost out of the bag. Call only after FindMissing returned null. */
	void Take(AActor* Builder, const TArray<FAshfallBuildCost>& Cost);

	/**
	 * Server: gives back Fraction (0..1) of the cost, rounded down per item. What does not fit into the bag lies on the
	 * floor in front of the builder.
	 */
	void Refund(AActor* Builder, const TArray<FAshfallBuildCost>& Cost, float Fraction);
}
