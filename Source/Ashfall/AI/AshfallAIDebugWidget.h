#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AI/AshfallAIDebugInterface.h"
#include "AshfallAIDebugWidget.generated.h"

/**
 * Screen part of the AI debug view. A badge over every AI (through walls, kept at the screen edge when it is
 * off screen), warnings between allies, noise / last seen / cover markers and a legend. Reads, never changes.
 */
UCLASS()
class ASHFALL_API UAshfallAIDebugWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static FLinearColor ColorFor(EAshfallAwareness Awareness);
	static const TCHAR* SymbolFor(EAshfallAwareness Awareness);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
