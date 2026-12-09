#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallGaitInterface.generated.h"

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallGaitInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Lets other systems (aiming, carrying, injuries, mud) slow the character down without knowing who drives
 * the movement speed. Every system uses its own Source name, the lowest active limit wins.
 */
class ASHFALL_API IAshfallGaitInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Gait") void SetSpeedLimit(FName Source, float MaxSpeed);
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Gait") void ClearSpeedLimit(FName Source);
	/** True while the player asks to run (key held or toggled). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Gait") bool IsRunRequested() const;
};
