#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallPromptWidget.generated.h"

class UAshfallInteractionComponent;

/** "F  Pick up ..." over what is in front of the player, and short notices. */
UCLASS()
class ASHFALL_API UAshfallPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UAshfallInteractionComponent> Interaction;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
