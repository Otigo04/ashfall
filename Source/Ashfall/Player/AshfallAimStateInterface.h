#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallAimStateInterface.generated.h"

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallAimStateInterface : public UInterface
{
	GENERATED_BODY()
};

/** Anything that can aim (firearms, bow, binoculars) tells the camera how far it is in, 0..1. */
class ASHFALL_API IAshfallAimStateInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Aim") float GetViewAimAlpha() const;
};
