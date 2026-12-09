#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallCrosshairWidget.generated.h"

class UAshfallWeaponComponent;

/** Three line crosshair whose gap equals the shot cone, plus hit marker and ammo counter. */
UCLASS()
class ASHFALL_API UAshfallCrosshairWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UAshfallWeaponComponent> Weapon;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
