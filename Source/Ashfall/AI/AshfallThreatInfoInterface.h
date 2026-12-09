#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallThreatInfoInterface.generated.h"

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallThreatInfoInterface : public UInterface
{
	GENERATED_BODY()
};

/** What an observer can read off an armed character: the AI uses it to push and to stay out of the crosshair. */
class ASHFALL_API IAshfallThreatInfoInterface
{
	GENERATED_BODY()

public:
	/** Reloading, empty or without a weapon in hand. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Threat") bool IsVulnerable() const;
	/** True while actively aiming or shooting; the ray is where the shots would go. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Threat") bool GetAimRay(FVector& Origin, FVector& Direction) const;
};
