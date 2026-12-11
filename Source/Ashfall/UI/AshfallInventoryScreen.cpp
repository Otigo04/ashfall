#include "UI/AshfallInventoryScreen.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameplayTagContainer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	// Slate takes linear colours: small numbers are already visible greys
	const FLinearColor DimColor(0.f, 0.f, 0.f, 0.62f);
	const FLinearColor PanelColor(0.0045f, 0.005f, 0.006f, 0.95f);
	const FLinearColor EdgeColor(0.09f, 0.085f, 0.07f, 1.f);
	const FLinearColor CellColor(0.011f, 0.012f, 0.014f, 1.f);
	const FLinearColor AccentColor(0.62f, 0.52f, 0.29f, 1.f);
	const FLinearColor TextColor(0.72f, 0.7f, 0.64f, 1.f);
	const FLinearColor QuietColor(0.3f, 0.3f, 0.28f, 1.f);
	const FLinearColor GoodColor(0.08f, 0.35f, 0.1f, 0.55f);
	const FLinearColor BadColor(0.45f, 0.06f, 0.05f, 0.55f);

	constexpr float Pad = 16.f;
	constexpr float TitleHeight = 34.f;
	constexpr float SlotLabelHeight = 20.f;
	constexpr float SlotGap = 8.f;
	constexpr float PanelGap = 28.f;
	constexpr float WeightHeight = 34.f;
	constexpr float ScreenMargin = 30.f;
	constexpr float MenuRow = 28.f;
	constexpr int32 SlotCount = static_cast<int32>(EAshfallEquipSlot::Count);
	/** Cells an equipment slot is wide. A slot is two cells tall. */
	constexpr int32 SlotWidthCells = 5;

	FText SlotName(int32 Index)
	{
		switch (static_cast<EAshfallEquipSlot>(Index))
		{
		case EAshfallEquipSlot::Back: return FText::FromString(TEXT("Back"));
		case EAshfallEquipSlot::Pistol: return FText::FromString(TEXT("Pistol"));
		case EAshfallEquipSlot::Primary: return FText::FromString(TEXT("Primary"));
		case EAshfallEquipSlot::Secondary: return FText::FromString(TEXT("Secondary"));
		default: return FText::GetEmpty();
		}
	}

	FString StatName(EAshfallItemStat Stat)
	{
		switch (Stat)
		{
		case EAshfallItemStat::Health: return TEXT("Health");
		case EAshfallItemStat::Hunger: return TEXT("Hunger");
		case EAshfallItemStat::Thirst: return TEXT("Thirst");
		case EAshfallItemStat::Stamina: return TEXT("Stamina");
		}
		return FString();
	}

	FString WeightText(float Kilograms)
	{
		return FString::Printf(TEXT("%.1f kg"), Kilograms);
	}

	/** Breaks text at spaces so no line is longer than Max characters. */
	void Wrap(const FString& Text, int32 Max, TArray<FString>& OutLines)
	{
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& Word : Words)
		{
			if (!Line.IsEmpty() && Line.Len() + Word.Len() + 1 > Max)
			{
				OutLines.Add(Line);
				Line.Reset();
			}
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + Word;
		}
		if (!Line.IsEmpty())
		{
			OutLines.Add(Line);
		}
	}

	FIntPoint FootprintOf(const UAshfallItemDefinition* Item, bool bRotated)
	{
		const FIntPoint Size = Item ? Item->Size : FIntPoint(1, 1);
		return bRotated ? FIntPoint(Size.Y, Size.X) : Size;
	}
}

UAshfallInventoryScreen::UAshfallInventoryScreen(const FObjectInitializer& Initializer) : Super(Initializer)
{
	SetIsFocusable(true);
	SetVisibilityInternal(ESlateVisibility::Visible);   // takes the mouse everywhere
}

// ---------------------------------------------------------------- layout and hit tests

void UAshfallInventoryScreen::SetLoot(UAshfallInventoryComponent* InLoot, AActor* InContainer, const FText& Title)
{
	Loot = InLoot;
	LootActor = InContainer;
	LootTitle = Title;
	Drag = FDrag();
	CloseMenu();
}

void UAshfallInventoryScreen::ClearLoot()
{
	Loot.Reset();
	LootActor.Reset();
	Drag = FDrag();
	CloseMenu();
}

UAshfallInventoryScreen::FLayout UAshfallInventoryScreen::MakeLayout(const FVector2D& Size) const
{
	FLayout Layout;
	const UAshfallInventoryComponent* Bag = Inventory.Get();
	const UAshfallInventoryComponent* Box = Loot.Get();
	const FIntPoint Grid = Bag ? Bag->GridSize : FIntPoint(7, 8);
	const FIntPoint LootCells = Box ? Box->GridSize : FIntPoint::ZeroValue;
	const int32 Panels = Box ? 3 : 2;

	// the cell size is the largest that lets both panels fit the screen
	const float FromEquipHeight = (Size.Y - 2.f * ScreenMargin - TitleHeight - Pad - SlotCount * (SlotLabelHeight + SlotGap)) / (SlotCount * 2.f);
	const float FromBagHeight = (Size.Y - 2.f * ScreenMargin - TitleHeight - Pad - WeightHeight) / FMath::Max3(Grid.Y, LootCells.Y, 1);
	const float FromWidth = (Size.X - 2.f * ScreenMargin - (Panels - 1) * PanelGap - 2.f * Panels * Pad) / (SlotWidthCells + FMath::Max(Grid.X, 1) + LootCells.X);
	const float C = FMath::Clamp(FMath::FloorToFloat(FMath::Min3(FromEquipHeight, FromBagHeight, FromWidth)), 22.f, 62.f);
	Layout.Cell = C;

	const float EquipWidth = SlotWidthCells * C + 2.f * Pad;
	const float BagWidth = Grid.X * C + 2.f * Pad;
	const float EquipHeight = TitleHeight + SlotCount * (SlotLabelHeight + 2.f * C + SlotGap) + Pad;
	const float BagHeight = TitleHeight + Grid.Y * C + WeightHeight + Pad;
	const float LootWidth = Box ? LootCells.X * C + 2.f * Pad : 0.f;
	const float LootHeight = Box ? TitleHeight + LootCells.Y * C + WeightHeight + Pad : 0.f;
	const float TotalWidth = EquipWidth + PanelGap + BagWidth + (Box ? PanelGap + LootWidth : 0.f);
	const float X0 = (Size.X - TotalWidth) * 0.5f;
	const float Top = FMath::Max(ScreenMargin * 0.5f, (Size.Y - FMath::Max3(EquipHeight, BagHeight, LootHeight)) * 0.5f);

	Layout.EquipPanel = FBox2D(FVector2D(X0, Top), FVector2D(X0 + EquipWidth, Top + EquipHeight));
	Layout.BagPanel = FBox2D(FVector2D(X0 + EquipWidth + PanelGap, Top), FVector2D(X0 + EquipWidth + PanelGap + BagWidth, Top + BagHeight));
	Layout.Grid = FBox2D(FVector2D(Layout.BagPanel.Min.X + Pad, Layout.BagPanel.Min.Y + TitleHeight),
		FVector2D(Layout.BagPanel.Min.X + Pad + Grid.X * C, Layout.BagPanel.Min.Y + TitleHeight + Grid.Y * C));
	if (Box)
	{
		const float LootX = X0 + EquipWidth + PanelGap + BagWidth + PanelGap;
		Layout.LootPanel = FBox2D(FVector2D(LootX, Top), FVector2D(LootX + LootWidth, Top + LootHeight));
		Layout.LootGrid = FBox2D(FVector2D(LootX + Pad, Top + TitleHeight),
			FVector2D(LootX + Pad + LootCells.X * C, Top + TitleHeight + LootCells.Y * C));
		const float ButtonWidth = FMath::Min(170.f, LootCells.X * C);
		Layout.TakeAll = FBox2D(FVector2D(Layout.LootGrid.Min.X, Layout.LootGrid.Max.Y + 6.f),
			FVector2D(Layout.LootGrid.Min.X + ButtonWidth, Layout.LootGrid.Max.Y + 6.f + 24.f));
	}
	for (int32 i = 0; i < SlotCount; ++i)
	{
		const float Y = Top + TitleHeight + i * (SlotLabelHeight + 2.f * C + SlotGap) + SlotLabelHeight;
		Layout.Slot[i] = FBox2D(FVector2D(X0 + Pad, Y), FVector2D(X0 + Pad + SlotWidthCells * C, Y + 2.f * C));
	}
	return Layout;
}

int32 UAshfallInventoryScreen::SlotAt(const FLayout& Layout, const FVector2D& At) const
{
	for (int32 i = 0; i < SlotCount; ++i)
	{
		if (Layout.Slot[i].IsInside(At))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool UAshfallInventoryScreen::CellAt(const FLayout& Layout, const FVector2D& At, FIntPoint& OutCell) const
{
	if (!Layout.Grid.IsInside(At))
	{
		return false;
	}
	const FVector2D Local = (At - Layout.Grid.Min) / Layout.Cell;
	OutCell = FIntPoint(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y));
	return true;
}

FIntPoint UAshfallInventoryScreen::DropCell(const FLayout& Layout, const FBox2D& Grid, const FVector2D& At) const
{
	const FVector2D Local = (At - Grid.Min) / Layout.Cell - Drag.Grab;
	return FIntPoint(FMath::RoundToInt32(Local.X), FMath::RoundToInt32(Local.Y));
}

bool UAshfallInventoryScreen::PickAt(const FLayout& Layout, const FVector2D& At, FDrag& OutDrag) const
{
	const UAshfallInventoryComponent* Bag = Inventory.Get();
	if (!Bag)
	{
		return false;
	}
	const int32 SlotIndex = SlotAt(Layout, At);
	if (SlotIndex != INDEX_NONE)
	{
		const FAshfallItemStack& Held = Bag->GetEquipped(static_cast<EAshfallEquipSlot>(SlotIndex));
		if (!Held.IsValid())
		{
			return false;
		}
		OutDrag = FDrag();
		OutDrag.bFromSlot = true;
		OutDrag.Slot = static_cast<EAshfallEquipSlot>(SlotIndex);
		OutDrag.Stack = Held;
		OutDrag.bRotated = false;
		const FIntPoint Footprint = FootprintOf(Held.Item, false);
		OutDrag.Grab = FVector2D(Footprint.X, Footprint.Y) * 0.5;
		return true;
	}
	FIntPoint Cell;
	if (CellAt(Layout, At, Cell))
	{
		if (const FAshfallItemStack* Stack = Bag->FindAt(Cell))
		{
			OutDrag = FDrag();
			OutDrag.Stack = *Stack;
			OutDrag.bRotated = Stack->bRotated;
			OutDrag.Grab = (At - Layout.Grid.Min) / Layout.Cell - FVector2D(Stack->Cell.X, Stack->Cell.Y);
			return true;
		}
	}
	if (const UAshfallInventoryComponent* Box = Loot.Get(); Box && Layout.LootGrid.IsInside(At))
	{
		const FVector2D Local = (At - Layout.LootGrid.Min) / Layout.Cell;
		if (const FAshfallItemStack* Stack = Box->FindAt(FIntPoint(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y))))
		{
			OutDrag = FDrag();
			OutDrag.bFromLoot = true;
			OutDrag.Stack = *Stack;
			OutDrag.bRotated = Stack->bRotated;
			OutDrag.Grab = Local - FVector2D(Stack->Cell.X, Stack->Cell.Y);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- actions

FText UAshfallInventoryScreen::UseLabel(const UAshfallItemDefinition* Item) const
{
	static const FGameplayTag Food = FGameplayTag::RequestGameplayTag(TEXT("Item.Consumable.Food"), false);
	static const FGameplayTag Drink = FGameplayTag::RequestGameplayTag(TEXT("Item.Consumable.Drink"), false);
	static const FGameplayTag Medical = FGameplayTag::RequestGameplayTag(TEXT("Item.Consumable.Medical"), false);
	if (Item->ItemTags.HasTag(Food)) { return FText::FromString(TEXT("Eat")); }
	if (Item->ItemTags.HasTag(Drink)) { return FText::FromString(TEXT("Drink")); }
	if (Item->ItemTags.HasTag(Medical)) { return FText::FromString(TEXT("Apply")); }
	return FText::FromString(TEXT("Use"));
}

void UAshfallInventoryScreen::BuildMenu(const FDrag& Item, const FVector2D& At)
{
	Menu.Reset();
	MenuAt = At;
	const UAshfallItemDefinition* Definition = Item.Stack.Item;
	if (!Inventory.IsValid() || !Definition)
	{
		return;
	}
	const TWeakObjectPtr<UAshfallInventoryComponent> Bag = Inventory;
	const TWeakObjectPtr<AActor> Box = LootActor;
	const int32 Id = Item.Stack.Id;

	if (Item.bFromLoot)
	{
		Menu.Add({ FText::FromString(TEXT("Take")), true, [Bag, Box, Id]
		{
			if (Bag.IsValid() && Box.IsValid()) { Bag->Server_TakeFromContainer(Box.Get(), Id, FIntPoint::ZeroValue, false, true); }
		} });
		return;
	}
	if (!Item.bFromSlot && Box.IsValid())
	{
		Menu.Add({ FText::FromString(TEXT("Put inside")), true, [Bag, Box, Id]
		{
			if (Bag.IsValid() && Box.IsValid()) { Bag->Server_PutIntoContainer(Box.Get(), Id, FIntPoint::ZeroValue, false, true); }
		} });
	}
	if (!Item.bFromSlot && Definition->bConsumable)
	{
		Menu.Add({ UseLabel(Definition), true, [Bag, Id] { if (Bag.IsValid()) { Bag->Server_UseItem(Id); } } });
	}
	if (!Item.bFromSlot)
	{
		for (const EAshfallEquipSlot Where : Definition->AllowedSlots)
		{
			const FText Label = FText::FromString(FString(TEXT("Equip: ")) + SlotName(static_cast<int32>(Where)).ToString());
			Menu.Add({ Label, true, [Bag, Id, Where] { if (Bag.IsValid()) { Bag->Server_EquipItem(Id, Where); } } });
		}
		if (Definition->Size.X != Definition->Size.Y)
		{
			const FIntPoint Cell = Item.Stack.Cell;
			const bool bTurned = !Item.Stack.bRotated;
			Menu.Add({ FText::FromString(TEXT("Rotate")), true, [Bag, Id, Cell, bTurned] { if (Bag.IsValid()) { Bag->Server_MoveItem(Id, Cell, bTurned); } } });
		}
	}
	else
	{
		const EAshfallEquipSlot Where = Item.Slot;
		Menu.Add({ FText::FromString(TEXT("Unequip")), true, [Bag, Where] { if (Bag.IsValid()) { Bag->Server_UnequipItem(Where); } } });
	}
	if (!Item.bFromSlot)
	{
		const int32 Count = Item.Stack.Count;
		if (Count > 1)
		{
			Menu.Add({ FText::FromString(TEXT("Drop one")), true, [Bag, Id] { if (Bag.IsValid()) { Bag->Server_DropItem(Id, 1); } } });
		}
		const FString All = Count > 1 ? TEXT("Drop all") : TEXT("Drop");
		Menu.Add({ FText::FromString(All), true, [Bag, Id, Count] { if (Bag.IsValid()) { Bag->Server_DropItem(Id, Count); } } });
	}
	if (Menu.IsEmpty())
	{
		Menu.Add({ FText::FromString(TEXT("No action available")), false, TFunction<void()>() });
	}
}

void UAshfallInventoryScreen::QuickAction(const FDrag& Item)
{
	UAshfallInventoryComponent* Bag = Inventory.Get();
	const UAshfallItemDefinition* Definition = Item.Stack.Item;
	if (!Bag || !Definition)
	{
		return;
	}
	if (Item.bFromLoot)
	{
		if (AActor* Box = LootActor.Get())
		{
			Bag->Server_TakeFromContainer(Box, Item.Stack.Id, FIntPoint::ZeroValue, false, true);
		}
		return;
	}
	if (Item.bFromSlot)
	{
		Bag->Server_UnequipItem(Item.Slot);
		return;
	}
	if (Definition->bConsumable)
	{
		Bag->Server_UseItem(Item.Stack.Id);
		return;
	}
	if (Definition->AllowedSlots.Num() > 0)
	{
		// a free slot first, otherwise swap into the first one
		EAshfallEquipSlot Chosen = Definition->AllowedSlots[0];
		for (const EAshfallEquipSlot Candidate : Definition->AllowedSlots)
		{
			if (!Bag->GetEquipped(Candidate).IsValid())
			{
				Chosen = Candidate;
				break;
			}
		}
		Bag->Server_EquipItem(Item.Stack.Id, Chosen);
	}
}

void UAshfallInventoryScreen::EndDrag(const FVector2D& At)
{
	UAshfallInventoryComponent* Bag = Inventory.Get();
	const FDrag Held = Drag;
	Drag = FDrag();
	if (!Bag || !Held.bActive || !Held.Stack.Item)
	{
		return;
	}
	const FLayout Layout = MakeLayout(LastSize);
	AActor* Box = LootActor.Get();
	if (Box && Layout.LootGrid.IsInside(At))
	{
		if (!Held.bFromSlot && !Held.bFromLoot)
		{
			Drag = Held;   // DropCell reads the grab offset
			const FIntPoint Cell = DropCell(Layout, Layout.LootGrid, At);
			Drag = FDrag();
			Bag->Server_PutIntoContainer(Box, Held.Stack.Id, Cell, Held.bRotated, false);
		}
		return;
	}
	const int32 SlotIndex = SlotAt(Layout, At);
	if (SlotIndex != INDEX_NONE)
	{
		const EAshfallEquipSlot Target = static_cast<EAshfallEquipSlot>(SlotIndex);
		if (!Held.bFromSlot && Held.bFromLoot && Box && Held.Stack.Item->CanEquipIn(Target))
			{
				Bag->Server_EquipFromContainer(Box, Held.Stack.Id, Target);
			}
			else if (!Held.bFromSlot && !Held.bFromLoot && Held.Stack.Item->CanEquipIn(Target))
		{
			Bag->Server_EquipItem(Held.Stack.Id, Target);
		}
		return;
	}
	if (!Layout.Grid.IsInside(At))
	{
		return;   // dropped somewhere else: nothing happens
	}
	Drag = Held;   // DropCell reads the grab offset
	const FIntPoint Cell = DropCell(Layout, Layout.Grid, At);
	Drag = FDrag();
	if (Held.bFromLoot)
	{
		if (Box)
		{
			Bag->Server_TakeFromContainer(Box, Held.Stack.Id, Cell, Held.bRotated, false);
		}
	}
	else if (Held.bFromSlot)
	{
		Bag->Server_UnequipItemTo(Held.Slot, Cell, Held.bRotated);
	}
	else if (Cell != Held.Stack.Cell || Held.bRotated != Held.Stack.bRotated)
	{
		Bag->Server_MoveItem(Held.Stack.Id, Cell, Held.bRotated);
	}
}

void UAshfallInventoryScreen::CloseScreen() const
{
	if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer()))
	{
		Controller->CloseInventory();
	}
}

// ---------------------------------------------------------------- menu geometry

FBox2D UAshfallInventoryScreen::MenuRect() const
{
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	float Width = 110.f;
	for (const FMenuEntry& Entry : Menu)
	{
		Width = FMath::Max<float>(Width, Measure->Measure(Entry.Label.ToString(), Font).X + 28.f);
	}
	const float Height = Menu.Num() * MenuRow + 8.f;
	FVector2D Min = MenuAt;
	Min.X = FMath::Min<double>(Min.X, LastSize.X - Width - 6.0);
	Min.Y = FMath::Min<double>(Min.Y, LastSize.Y - Height - 6.0);
	return FBox2D(Min, Min + FVector2D(Width, Height));
}

int32 UAshfallInventoryScreen::MenuEntryAt(const FVector2D& At) const
{
	const FBox2D Rect = MenuRect();
	if (Menu.IsEmpty() || !Rect.IsInside(At))
	{
		return INDEX_NONE;
	}
	return FMath::Clamp(FMath::FloorToInt32((At.Y - Rect.Min.Y - 4.0) / MenuRow), 0, Menu.Num() - 1);
}

// ---------------------------------------------------------------- input

void UAshfallInventoryScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	LastSize = MyGeometry.GetLocalSize();
}

FReply UAshfallInventoryScreen::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D At = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	Mouse = At;
	const bool bLeft = Event.GetEffectingButton() == EKeys::LeftMouseButton;
	const bool bRight = Event.GetEffectingButton() == EKeys::RightMouseButton;

	if (!Menu.IsEmpty())
	{
		const int32 Entry = MenuEntryAt(At);
		if (bLeft && Entry != INDEX_NONE && Menu[Entry].bEnabled && Menu[Entry].Action)
		{
			const TFunction<void()> Action = Menu[Entry].Action;
			CloseMenu();
			Action();
			return FReply::Handled();
		}
		CloseMenu();
		if (bLeft)
		{
			return FReply::Handled();
		}
	}

	const FLayout Layout = MakeLayout(LastSize);
	if (bLeft && Loot.IsValid() && Layout.TakeAll.IsInside(At))
	{
		if (UAshfallInventoryComponent* Bag = Inventory.Get(); Bag && LootActor.IsValid())
		{
			Bag->Server_TakeAllFromContainer(LootActor.Get());
		}
		return FReply::Handled();
	}
	FDrag Picked;
	if (bLeft && PickAt(Layout, At, Picked))
	{
		Drag = Picked;
		Drag.bActive = true;
	}
	else if (bRight && PickAt(Layout, At, Picked))
	{
		BuildMenu(Picked, At);
	}
	return FReply::Handled();
}

FReply UAshfallInventoryScreen::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D At = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Menu.IsEmpty())
	{
		FDrag Picked;
		if (PickAt(MakeLayout(LastSize), At, Picked))
		{
			Drag = FDrag();
			QuickAction(Picked);
		}
	}
	return FReply::Handled();
}

FReply UAshfallInventoryScreen::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Drag.bActive)
	{
		EndDrag(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	}
	return FReply::Handled();
}

FReply UAshfallInventoryScreen::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Mouse = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	return FReply::Handled();
}

FReply UAshfallInventoryScreen::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape && !Menu.IsEmpty())
	{
		CloseMenu();
		return FReply::Handled();
	}
	if (Key == EKeys::Tab || Key == EKeys::Escape)
	{
		CloseScreen();
		return FReply::Handled();
	}
	if (Key == EKeys::R && Drag.bActive && !Drag.bFromSlot && !Drag.bFromLoot && Drag.Stack.Item && Drag.Stack.Item->Size.X != Drag.Stack.Item->Size.Y)
	{
		Drag.bRotated = !Drag.bRotated;
		const FIntPoint Footprint = FootprintOf(Drag.Stack.Item, Drag.bRotated);
		Drag.Grab = FVector2D(Footprint.X, Footprint.Y) * 0.5;
		return FReply::Handled();
	}
	return FReply::Handled();
}

// ---------------------------------------------------------------- painting

const FSlateBrush* UAshfallInventoryScreen::IconBrush(UTexture2D* Texture) const
{
	if (!Texture)
	{
		return nullptr;
	}
	TSharedPtr<FSlateBrush>& Brush = Brushes.FindOrAdd(Texture);
	if (!Brush.IsValid())
	{
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Texture);
		Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		Brush->DrawAs = ESlateBrushDrawType::Image;
	}
	return Brush.Get();
}

int32 UAshfallInventoryScreen::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallInventoryComponent* Bag = Inventory.Get();
	if (!Bag)
	{
		return LayerId;
	}

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FLayout Layout = MakeLayout(Size);
	const float C = Layout.Cell;

	auto Box = [&](const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), White, ESlateDrawEffect::None, Color);
	};
	auto Rect = [&](const FBox2D& Area, const FLinearColor& Color, int32 Layer) { Box(Area.Min, Area.GetSize(), Color, Layer); };
	auto Frame = [&](const FBox2D& Area, const FLinearColor& Color, int32 Layer)
	{
		const FVector2D S = Area.GetSize();
		Box(Area.Min, FVector2D(S.X, 1.0), Color, Layer);
		Box(FVector2D(Area.Min.X, Area.Max.Y - 1.0), FVector2D(S.X, 1.0), Color, Layer);
		Box(Area.Min, FVector2D(1.0, S.Y), Color, Layer);
		Box(FVector2D(Area.Max.X - 1.0, Area.Min.Y), FVector2D(1.0, S.Y), Color, Layer);
	};
	auto Text = [&](const FString& String, int32 FontSize, const FVector2D& Position, const FLinearColor& Color, int32 Layer, const FName& Style = "Bold")
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Style, FontSize);
		FSlateDrawElement::MakeText(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Measure->Measure(String, Font), FSlateLayoutTransform(Position)), String, Font,
			ESlateDrawEffect::None, Color);
	};

	// one item tile; Area is exactly the cells it covers (or the fitted box in a slot)
	auto DrawItem = [&](const FAshfallItemStack& Stack, const FBox2D& Area, float Alpha, int32 Layer)
	{
		const UAshfallItemDefinition* Definition = Stack.Item;
		if (!Definition)
		{
			return;
		}
		const FBox2D Inner(Area.Min + FVector2D(1.5, 1.5), Area.Max - FVector2D(1.5, 1.5));
		FLinearColor Fill(Definition->Tint.R * 1.8f + 0.02f, Definition->Tint.G * 1.8f + 0.02f, Definition->Tint.B * 1.8f + 0.02f, Alpha);
		Rect(Inner, Fill, Layer);
		Frame(Inner, FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, Alpha * 0.55f), Layer + 1);
		if (const FSlateBrush* Icon = IconBrush(Definition->Icon))
		{
			FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1,
				AllottedGeometry.ToPaintGeometry(Inner.GetSize() - FVector2D(6, 6), FSlateLayoutTransform(Inner.Min + FVector2D(3, 3))),
				Icon, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Alpha));
		}
		else
		{
			const FText& Name = Definition->ShortName.IsEmpty() ? Definition->DisplayName : Definition->ShortName;
			OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.ToPaintGeometry(Inner.GetSize(), FSlateLayoutTransform(Inner.Min))));
			// words that do not fit the tile go to the next line
			TArray<FString> Words;
			Name.ToString().ParseIntoArray(Words, TEXT(" "), true);
			const float LineWidth = static_cast<float>(Inner.GetSize().X) - 8.f;
			FString Line;
			float LineY = 3.f;
			for (const FString& Word : Words)
			{
				const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				if (!Line.IsEmpty() && Measure->Measure(Candidate, FCoreStyle::GetDefaultFontStyle("Bold", 11)).X > LineWidth)
				{
					Text(Line, 11, Inner.Min + FVector2D(4, LineY), FLinearColor(TextColor.R, TextColor.G, TextColor.B, Alpha), Layer + 2);
					LineY += 13.f;
					Line = Word;
				}
				else
				{
					Line = Candidate;
				}
			}
			Text(Line, 11, Inner.Min + FVector2D(4, LineY), FLinearColor(TextColor.R, TextColor.G, TextColor.B, Alpha), Layer + 2);
			OutDrawElements.PopClip();
		}
		if (Stack.Count > 1)
		{
			const FString Count = FString::Printf(TEXT("x%d"), Stack.Count);
			const FVector2D Extent = Measure->Measure(Count, FCoreStyle::GetDefaultFontStyle("Bold", 11));
			Text(Count, 11, Inner.Max - Extent - FVector2D(3, 2), FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, Alpha), Layer + 3);
		}
	};

	const int32 L = LayerId;
	Rect(FBox2D(FVector2D::ZeroVector, Size), DimColor, L);

	// ---- equipment
	Rect(Layout.EquipPanel, PanelColor, L + 1);
	Frame(Layout.EquipPanel, EdgeColor, L + 2);
	Text(TEXT("EQUIPMENT"), 14, Layout.EquipPanel.Min + FVector2D(Pad, 8), AccentColor, L + 3);
	for (int32 i = 0; i < SlotCount; ++i)
	{
		const EAshfallEquipSlot Which = static_cast<EAshfallEquipSlot>(i);
		const FBox2D& Area = Layout.Slot[i];
		Text(SlotName(i).ToString(), 11, Area.Min - FVector2D(0, SlotLabelHeight - 3), QuietColor, L + 3);
		Rect(Area, CellColor, L + 3);
		Frame(Area, EdgeColor, L + 4);

		const bool bDragged = Drag.bActive && Drag.bFromSlot && Drag.Slot == Which;
		const FAshfallItemStack& Held = Bag->GetEquipped(Which);
		if (Held.IsValid() && !bDragged)
		{
			const FIntPoint Footprint = FootprintOf(Held.Item, false);
			const float Fit = FMath::Min3(static_cast<float>(Area.GetSize().X / Footprint.X), static_cast<float>(Area.GetSize().Y / Footprint.Y), C);
			const FVector2D Tile(Footprint.X * Fit, Footprint.Y * Fit);
			const FVector2D At = Area.GetCenter() - Tile * 0.5;
			DrawItem(Held, FBox2D(At, At + Tile), 1.f, L + 5);
		}
		if (Drag.bActive && !Drag.bFromSlot && !Drag.bFromLoot && Drag.Stack.Item)
		{
			if (Drag.Stack.Item->CanEquipIn(Which))
			{
				Rect(Area, Area.IsInside(Mouse) ? GoodColor : FLinearColor(0.08f, 0.35f, 0.1f, 0.18f), L + 9);
			}
		}
	}

	// ---- bag
	Rect(Layout.BagPanel, PanelColor, L + 1);
	Frame(Layout.BagPanel, EdgeColor, L + 2);
	Text(TEXT("INVENTORY"), 14, Layout.BagPanel.Min + FVector2D(Pad, 8), AccentColor, L + 3);
	for (int32 Y = 0; Y < Bag->GridSize.Y; ++Y)
	{
		for (int32 X = 0; X < Bag->GridSize.X; ++X)
		{
			Box(Layout.Grid.Min + FVector2D(X * C + 1, Y * C + 1), FVector2D(C - 2, C - 2), CellColor, L + 3);
		}
	}
	for (const FAshfallItemStack& Stack : Bag->GetItems())
	{
		if (!Stack.IsValid() || (Drag.bActive && !Drag.bFromSlot && !Drag.bFromLoot && Drag.Stack.Id == Stack.Id))
		{
			continue;
		}
		const FIntPoint Footprint = Stack.Footprint();
		const FVector2D Min = Layout.Grid.Min + FVector2D(Stack.Cell.X, Stack.Cell.Y) * C;
		DrawItem(Stack, FBox2D(Min, Min + FVector2D(Footprint.X, Footprint.Y) * C), 1.f, L + 5);
	}
	Text(FString(TEXT("Weight: ")) + WeightText(Bag->GetWeight()), 12, FVector2D(Layout.Grid.Min.X, Layout.Grid.Max.Y + 10), TextColor, L + 3);

	// ---- loot panel (a container is open)
	const UAshfallInventoryComponent* LootBox = Loot.Get();
	if (LootBox)
	{
		Rect(Layout.LootPanel, PanelColor, L + 1);
		Frame(Layout.LootPanel, EdgeColor, L + 2);
		Text(LootTitle.ToString().ToUpper(), 14, Layout.LootPanel.Min + FVector2D(Pad, 8), AccentColor, L + 3);
		for (int32 Y = 0; Y < LootBox->GridSize.Y; ++Y)
		{
			for (int32 X = 0; X < LootBox->GridSize.X; ++X)
			{
				Box(Layout.LootGrid.Min + FVector2D(X * C + 1, Y * C + 1), FVector2D(C - 2, C - 2), CellColor, L + 3);
			}
		}
		for (const FAshfallItemStack& Stack : LootBox->GetItems())
		{
			if (!Stack.IsValid() || (Drag.bActive && Drag.bFromLoot && Drag.Stack.Id == Stack.Id))
			{
				continue;
			}
			const FIntPoint Footprint = Stack.Footprint();
			const FVector2D Min = Layout.LootGrid.Min + FVector2D(Stack.Cell.X, Stack.Cell.Y) * C;
			DrawItem(Stack, FBox2D(Min, Min + FVector2D(Footprint.X, Footprint.Y) * C), 1.f, L + 5);
		}
		const bool bHot = Layout.TakeAll.IsInside(Mouse) && Menu.IsEmpty();
		Rect(Layout.TakeAll, bHot ? FLinearColor(0.05f, 0.045f, 0.03f, 1.f) : CellColor, L + 3);
		Frame(Layout.TakeAll, bHot ? AccentColor : EdgeColor, L + 4);
		Text(TEXT("Take all"), 12, Layout.TakeAll.Min + FVector2D(12, 4), bHot ? AccentColor : TextColor, L + 5);
	}

	// ---- where a drag would land
	if (Drag.bActive && Drag.Stack.Item)
	{
		const FIntPoint Footprint = FootprintOf(Drag.Stack.Item, Drag.bRotated);
		auto ShowDrop = [&](const UAshfallInventoryComponent* Target, const FBox2D& Grid, int32 IgnoreId, bool bAllowMerge)
		{
			const FIntPoint Cell = DropCell(Layout, Grid, Mouse);
			const FAshfallItemStack* Under = Target->FindAt(Cell);
			const bool bMerge = bAllowMerge && Under && Under->Id != IgnoreId && Under->Item == Drag.Stack.Item
				&& Under->Count < Under->Item->MaxStack;
			const bool bFits = Target->IsFree(Cell, Footprint, IgnoreId) || bMerge;
			const FVector2D Min = Grid.Min + FVector2D(Cell.X, Cell.Y) * C;
			OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.ToPaintGeometry(Grid.GetSize(), FSlateLayoutTransform(Grid.Min))));
			Box(Min, FVector2D(Footprint.X, Footprint.Y) * C, bFits ? GoodColor : BadColor, L + 8);
			OutDrawElements.PopClip();
		};
		if (Layout.Grid.IsInside(Mouse))
		{
			ShowDrop(Bag, Layout.Grid, (Drag.bFromSlot || Drag.bFromLoot) ? 0 : Drag.Stack.Id, !Drag.bFromSlot);
		}
		else if (LootBox && !Drag.bFromSlot && !Drag.bFromLoot && Layout.LootGrid.IsInside(Mouse))
		{
			ShowDrop(LootBox, Layout.LootGrid, 0, true);
		}
		// the item hangs on the cursor
		const FVector2D GhostMin = Mouse - Drag.Grab * C;
		DrawItem(Drag.Stack, FBox2D(GhostMin, GhostMin + FVector2D(Footprint.X, Footprint.Y) * C), 0.88f, L + 12);
	}

	// ---- tooltip
	FDrag Hover;
	if (!Drag.bActive && Menu.IsEmpty() && PickAt(Layout, Mouse, Hover) && Hover.Stack.Item)
	{
		const UAshfallItemDefinition* Definition = Hover.Stack.Item;
		TArray<FString> Lines;
		Wrap(Definition->Description.ToString(), 38, Lines);
		Lines.Add(FString(TEXT("Weight: ")) + WeightText(Definition->Weight) + (Hover.Stack.Count > 1 ? TEXT(" each") : TEXT("")));
		for (const FAshfallItemEffect& Effect : Definition->Effects)
		{
			if (!FMath::IsNearlyZero(Effect.Amount))
			{
				Lines.Add(FString::Printf(TEXT("%s %s%.0f"), *StatName(Effect.Stat), Effect.Amount > 0.f ? TEXT("+") : TEXT("-"), FMath::Abs(Effect.Amount)));
			}
		}
		const FString Title = Definition->DisplayName.ToString();
		float Width = Measure->Measure(Title, FCoreStyle::GetDefaultFontStyle("Bold", 13)).X;
		for (const FString& Line : Lines)
		{
			Width = FMath::Max<float>(Width, Measure->Measure(Line, FCoreStyle::GetDefaultFontStyle("Regular", 11)).X);
		}
		const FVector2D Extent(Width + 24.f, 30.f + Lines.Num() * 16.f);
		FVector2D At = Mouse + FVector2D(18, 18);
		At.X = FMath::Min<double>(At.X, Size.X - Extent.X - 6.0);
		At.Y = FMath::Min<double>(At.Y, Size.Y - Extent.Y - 6.0);
		Box(At, Extent, FLinearColor(0.004f, 0.004f, 0.005f, 0.97f), L + 14);
		Frame(FBox2D(At, At + Extent), EdgeColor, L + 15);
		Text(Title, 13, At + FVector2D(12, 6), AccentColor, L + 16);
		for (int32 i = 0; i < Lines.Num(); ++i)
		{
			Text(Lines[i], 11, At + FVector2D(12, 28 + i * 16), TextColor, L + 16, "Regular");
		}
	}

	// ---- context menu
	if (!Menu.IsEmpty())
	{
		const FBox2D Area = MenuRect();
		Rect(Area, FLinearColor(0.004f, 0.004f, 0.005f, 0.98f), L + 20);
		Frame(Area, EdgeColor, L + 21);
		const int32 Hot = MenuEntryAt(Mouse);
		for (int32 i = 0; i < Menu.Num(); ++i)
		{
			const FVector2D Row = Area.Min + FVector2D(0, 4 + i * MenuRow);
			if (i == Hot && Menu[i].bEnabled)
			{
				Box(Row + FVector2D(2, 0), FVector2D(Area.GetSize().X - 4, MenuRow), FLinearColor(0.05f, 0.045f, 0.03f, 1.f), L + 21);
			}
			Text(Menu[i].Label.ToString(), 12, Row + FVector2D(14, 5), Menu[i].bEnabled ? TextColor : QuietColor, L + 22);
		}
	}
	return L + 24;
}
