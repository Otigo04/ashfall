#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallCombatHudWidget.generated.h"

/**
 * Crosshair, hit marker and ammunition of the weapon the local player has drawn. Draws what the firearm component
 * of the local character reports, holds no logic of its own and shows nothing while the inventory screen is open.
 */
UCLASS()
class ASHFALL_API UAshfallCombatHudWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
