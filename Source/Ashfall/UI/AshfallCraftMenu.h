#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "AshfallCraftMenu.generated.h"

class UAshfallCraftingComponent;
class UAshfallRecipe;

/**
 * The crafting menu, opened with E at a workbench: the recipes of the station on the left, the open one on the right with
 * what it needs, what the player has and a Craft button; while the work runs a progress bar. Drawn in code like the
 * build menu. It shows state and asks the crafting component to start or stop; it closes itself when the player walks
 * away from the station. Esc, Tab, a right click or a click outside close it.
 */
UCLASS()
class ASHFALL_API UAshfallCraftMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	UAshfallCraftMenu(const FObjectInitializer& Initializer);

	TWeakObjectPtr<UAshfallCraftingComponent> Crafting;
	/** The station that was used to open the menu; only its recipes are listed. */
	FGameplayTag Station;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	struct FLayout
	{
		FBox2D Panel = FBox2D(ForceInit);
		TArray<FBox2D> Rows;
		FBox2D Button = FBox2D(ForceInit);
		FBox2D Bar = FBox2D(ForceInit);
	};

	FLayout MakeLayout(const FVector2D& Size) const;
	void CloseMenu() const;
	void StartOrStop();

	TArray<const UAshfallRecipe*> Recipes;
	int32 Selected = 0;
	FVector2D Mouse = FVector2D::ZeroVector;
	float WatchTimer = 0.f;
};
