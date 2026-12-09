#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "AshfallAIDebugComponent.generated.h"

class UAshfallAIDebugWidget;
struct FAshfallAIDebugInfo;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnAIDebug, bool, bEnabled);

/**
 * AI debug view for the local player, toggled with a key: state symbols over every AI that implements
 * IAshfallAIDebugInterface, their sight cones, cover spots, last known positions and warnings to allies.
 * Server side data only exists on a listen server or in single player.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallAIDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallAIDebugComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI Debug") FKey ToggleKey = EKeys::N;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI Debug") bool bStartEnabled = false;
	/** Sight cones, cover boxes and lines drawn into the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI Debug") bool bDrawWorld = true;

	UPROPERTY(BlueprintAssignable, Category = "AI Debug") FAshfallOnAIDebug OnDebugToggled;

	UFUNCTION(BlueprintCallable, Category = "AI Debug") void SetDebugEnabled(bool bEnable);
	UFUNCTION(BlueprintPure, Category = "AI Debug") bool IsDebugEnabled() const { return bEnabled; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void DrawWorld() const;

	UPROPERTY(Transient) TObjectPtr<UAshfallAIDebugWidget> Widget;
	bool bEnabled = false;
	bool bStarted = false;
};
