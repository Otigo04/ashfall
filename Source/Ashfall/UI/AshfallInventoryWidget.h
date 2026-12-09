#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interaction/AshfallInteractionComponent.h"
#include "AshfallInventoryWidget.generated.h"

class UTexture2D;

/** Areas of the screen that hold items. */
enum class EAshfallZone : uint8
{
	None,
	Other,       // ground or searched body, left
	Backpack,    // right
	Slot0,
	Slot1
};

/**
 * The inventory screen, drawn in code. Left: ground or body. Right: two weapon slots and the backpack.
 * Drag with the left mouse button, R turns, Ctrl + click or double click moves to the other side,
 * right click uses, dragging into the open middle drops, Tab or Esc closes.
 * Shows state and sends requests to UAshfallInteractionComponent; it changes nothing itself.
 */
UCLASS()
class ASHFALL_API UAshfallInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UAshfallInventoryWidget(const FObjectInitializer& Initializer);

	TWeakObjectPtr<UAshfallInteractionComponent> Interaction;

	// the pointer logic, in widget coordinates; mouse events and the self test both come through here
	void PointerDown(const FVector2D& At, bool bQuick);
	void PointerMove(const FVector2D& At);
	void PointerUp(const FVector2D& At);
	void UsePressed(const FVector2D& At);
	void RotatePressed();
	/** Centre of a cell in widget coordinates, for the self test. */
	FVector2D CellCenter(EAshfallZone Zone, const FIntPoint& Cell) const;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	struct FLayout
	{
		float Cell = 56.f;
		FBox2D Other = FBox2D(ForceInit);
		FBox2D Backpack = FBox2D(ForceInit);
		FBox2D Slot[2];
		FBox2D LeftPanel = FBox2D(ForceInit);
		FBox2D RightPanel = FBox2D(ForceInit);
	};

	/** Where a drag would end. */
	struct FTarget
	{
		EAshfallZone Zone = EAshfallZone::None;
		FIntPoint Cell = FIntPoint::ZeroValue;
		bool bValid = false;
		bool bDrop = false;   // the open middle: onto the floor
	};

	FLayout MakeLayout(const FVector2D& Size) const;
	UAshfallInventoryComponent* ContainerOf(EAshfallZone Zone) const;
	EAshfallZone ZoneAt(const FLayout& Layout, const FVector2D& At) const;
	FAshfallItemRef ItemAt(const FLayout& Layout, const FVector2D& At, FBox2D* OutRect = nullptr) const;
	FTarget TargetAt(const FLayout& Layout, const FVector2D& At) const;
	const FSlateBrush* IconBrush(UTexture2D* Texture) const;

	FVector2D LastSize = FVector2D(1920, 1080);
	FVector2D Mouse = FVector2D::ZeroVector;
	FVector2D PressedAt = FVector2D::ZeroVector;
	FAshfallItemRef Dragged;
	FAshfallItemStack DraggedStack;
	FVector2D Grab = FVector2D::ZeroVector;   // cursor inside the dragged item, in cells
	bool bDragging = false;
	mutable TMap<TObjectKey<UTexture2D>, TSharedPtr<FSlateBrush>> Brushes;
};
