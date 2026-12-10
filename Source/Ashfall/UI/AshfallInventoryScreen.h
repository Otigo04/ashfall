#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallInventoryScreen.generated.h"

class UTexture2D;

/**
 * The inventory screen, drawn in code. Left: equipment slots (back, pistol, primary, secondary). Middle: the bag grid.
 * Drag with the left mouse button, R turns the dragged item, right click opens a menu with what can be done,
 * double click does the obvious thing (eat, equip, put away). Tab or Esc closes.
 *
 * It only shows the replicated state and sends requests (Server_ RPCs of the inventory component); the server
 * decides. Holds no gameplay logic. With a container open (SetLoot) a third panel on the right shows its content:
 * drag between the two grids, double click moves one item over, "Alles nehmen" takes everything that fits.
 */
UCLASS()
class ASHFALL_API UAshfallInventoryScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	UAshfallInventoryScreen(const FObjectInitializer& Initializer);

	TWeakObjectPtr<UAshfallInventoryComponent> Inventory;

	/** Shows the loot panel for this container content. Container is the actor the requests name. */
	void SetLoot(UAshfallInventoryComponent* InLoot, AActor* InContainer, const FText& Title);
	void ClearLoot();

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
		float Cell = 48.f;
		FBox2D EquipPanel = FBox2D(ForceInit);
		FBox2D BagPanel = FBox2D(ForceInit);
		FBox2D Grid = FBox2D(ForceInit);
		FBox2D LootPanel = FBox2D(ForceInit);
		FBox2D LootGrid = FBox2D(ForceInit);
		FBox2D TakeAll = FBox2D(ForceInit);
		FBox2D Slot[static_cast<int32>(EAshfallEquipSlot::Count)];
	};

	/** What the pointer holds while dragging. */
	struct FDrag
	{
		bool bActive = false;
		bool bFromSlot = false;
		bool bFromLoot = false;
		EAshfallEquipSlot Slot = EAshfallEquipSlot::Back;
		FAshfallItemStack Stack;
		bool bRotated = false;
		FVector2D Grab = FVector2D::ZeroVector;   // cursor inside the item, in cells
	};

	struct FMenuEntry
	{
		FText Label;
		bool bEnabled = true;
		TFunction<void()> Action;
	};

	FLayout MakeLayout(const FVector2D& Size) const;
	/** Equipment slot under the point, or INDEX_NONE. */
	int32 SlotAt(const FLayout& Layout, const FVector2D& At) const;
	bool CellAt(const FLayout& Layout, const FVector2D& At, FIntPoint& OutCell) const;
	/** Top left cell of a dragged item that is dropped at At on this grid. */
	FIntPoint DropCell(const FLayout& Layout, const FBox2D& Grid, const FVector2D& At) const;
	/** The item under the point, in the grid or a slot. Fills the drag description when found. */
	bool PickAt(const FLayout& Layout, const FVector2D& At, FDrag& OutDrag) const;
	FBox2D MenuRect() const;
	int32 MenuEntryAt(const FVector2D& At) const;

	void BuildMenu(const FDrag& Item, const FVector2D& At);
	void CloseMenu() { Menu.Reset(); }
	void QuickAction(const FDrag& Item);
	void EndDrag(const FVector2D& At);
	void CloseScreen() const;
	FText UseLabel(const UAshfallItemDefinition* Item) const;
	const FSlateBrush* IconBrush(UTexture2D* Texture) const;

	TWeakObjectPtr<UAshfallInventoryComponent> Loot;
	TWeakObjectPtr<AActor> LootActor;
	FText LootTitle;

	FVector2D LastSize = FVector2D(1920, 1080);
	FVector2D Mouse = FVector2D::ZeroVector;
	FDrag Drag;
	TArray<FMenuEntry> Menu;
	FVector2D MenuAt = FVector2D::ZeroVector;
	mutable TMap<TObjectKey<UTexture2D>, TSharedPtr<FSlateBrush>> Brushes;
};
