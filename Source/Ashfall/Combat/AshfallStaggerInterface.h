#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallStaggerInterface.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UAshfallStaggerInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something that can be knocked off balance by a heavy hit (zombies in M5, the training dummy in M4f).
 * Called on the server by melee hits; the implementer decides what staggering means (stop, play a montage).
 */
class ASHFALL_API IAshfallStaggerInterface
{
	GENERATED_BODY()

public:
	/** Server: knocked off balance for Seconds. FromDirection points from the attacker towards the target. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Combat")
	void ApplyStagger(float Seconds, FVector FromDirection, AActor* Attacker);
};
