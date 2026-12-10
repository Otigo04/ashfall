#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallMoodleWidget.generated.h"

class UAshfallSurvivalStatsComponent;

/**
 * Moodles at the lower left, like Project Zomboid: a small tile with a short label per vital that is not fine.
 * Never shows a number. Reads the stats component, holds no logic of its own.
 */
UCLASS()
class ASHFALL_API UAshfallMoodleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UAshfallSurvivalStatsComponent> Stats;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
