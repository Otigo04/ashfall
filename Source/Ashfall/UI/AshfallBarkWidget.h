#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallBarkWidget.generated.h"

/** Subtitles of nearby characters, above their heads. Drawn from every UAshfallBarkComponent in the world. */
UCLASS()
class ASHFALL_API UAshfallBarkWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") float Range = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") float ShowSeconds = 2.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") int32 FontSize = 11;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
