#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallVitalsWidget.generated.h"

class UAshfallVitalsComponent;

/** Draws the player's health, hit feedback, enemy health bars and the death message. Reads, never changes. */
UCLASS()
class ASHFALL_API UAshfallVitalsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UAshfallVitalsComponent> Vitals;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
