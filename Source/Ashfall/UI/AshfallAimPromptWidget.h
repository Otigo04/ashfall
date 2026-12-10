#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallAimPromptWidget.generated.h"

/**
 * The line under the crosshair that tells what the interact key does ("[E] Canned Beans aufheben"). Reads the
 * interactable the local character is aiming at, holds no logic of its own and shows nothing while the inventory
 * screen is open.
 */
UCLASS()
class ASHFALL_API UAshfallAimPromptWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
