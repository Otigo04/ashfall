#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AshfallBuildMenu.generated.h"

class UAshfallBuildingComponent;
class UAshfallBuildPieceDefinition;

/**
 * The build menu (B): tabs on the left (floors, walls, roofs ...), the pieces of the open tab as tiles on the right with
 * what they cost and what is missing. A click picks the piece and starts build mode with it; Esc, B or a click outside
 * closes it. Drawn in code like the inventory screen. It shows state and sends no requests of its own: picking only
 * tells the local building component which piece the preview shows.
 */
UCLASS()
class ASHFALL_API UAshfallBuildMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	UAshfallBuildMenu(const FObjectInitializer& Initializer);

	TWeakObjectPtr<UAshfallBuildingComponent> Building;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	struct FTile
	{
		int32 Index = INDEX_NONE;   // into the settings list, what SelectPiece takes
		const UAshfallBuildPieceDefinition* Piece = nullptr;
		FBox2D Box = FBox2D(ForceInit);
	};
	struct FLayout
	{
		FBox2D Panel = FBox2D(ForceInit);
		TArray<FBox2D> Tabs;
		TArray<FTile> Tiles;   // of the open tab
	};

	void Collect();
	FLayout MakeLayout(const FVector2D& Size) const;
	void Choose(int32 Index);
	void CloseMenu() const;

	/** All pieces, by tab. */
	TArray<FText> TabNames;
	TArray<TArray<int32>> TabPieces;   // settings indices per tab
	TArray<const UAshfallBuildPieceDefinition*> Pieces;
	int32 OpenTab = 0;
	FVector2D Mouse = FVector2D::ZeroVector;
};
