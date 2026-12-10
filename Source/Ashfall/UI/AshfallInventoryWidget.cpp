#include "UI/AshfallInventoryWidget.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallWeaponDefinition.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	// Slate takes linear colours: small numbers are already visible greys
	const FLinearColor PanelColor(0.0045f, 0.005f, 0.006f, 0.94f);
	const FLinearColor EdgeColor(0.09f, 0.085f, 0.07f, 1.f);
	const FLinearColor CellColor(0.011f, 0.012f, 0.014f, 1.f);
	const FLinearColor FloorCellColor(0.017f, 0.014f, 0.010f, 1.f);
	const FLinearColor FloorMarkColor(0.065f, 0.052f, 0.034f, 1.f);
	const FLinearColor AccentColor(0.62f, 0.52f, 0.29f, 1.f);
	const FLinearColor TextColor(0.72f, 0.7f, 0.64f, 1.f);
	const FLinearColor DimColor(0.22f, 0.22f, 0.21f, 1.f);
}

UAshfallInventoryWidget::UAshfallInventoryWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
	SetIsFocusable(true);
	SetVisibilityInternal(ESlateVisibility::Visible);   // takes the mouse everywhere
}

UAshfallInventoryWidget::FLayout UAshfallInventoryWidget::MakeLayout(const FVector2D& Size) const
{
	FLayout Layout;
	const UAshfallInteractionComponent* Source = Interaction.Get();
	const UAshfallInventoryComponent* Mine = Source ? Source->GetBackpack() : nullptr;
	const UAshfallInventoryComponent* Theirs = Source ? Source->GetOtherSide() : nullptr;
	if (!Mine || !Theirs)
	{
		return Layout;
	}
	const FIntPoint My = Mine->GridSize;
	const FIntPoint Their = Theirs->GridSize;
	// two slots of 2 rows above the backpack decide the cell size
	const float Rows = FMath::Max<float>(My.Y + 4.f, Their.Y);
	const float C = FMath::Clamp(FMath::FloorToFloat((Size.Y - 230.f) / Rows), 30.f, 62.f);
	const float Pad = 16.f;
	const float Top = FMath::Max(24.f, (Size.Y - (Rows * C + 190.f)) * 0.5f);
	Layout.Cell = C;

	const float LeftX = 36.f;
	Layout.LeftPanel = FBox2D(FVector2D(LeftX, Top), FVector2D(LeftX + Their.X * C + Pad * 2, Top + Their.Y * C + 60.f + Pad));
	Layout.Other = FBox2D(FVector2D(LeftX + Pad, Top + 56.f), FVector2D(LeftX + Pad + Their.X * C, Top + 56.f + Their.Y * C));

	const float RightX = Size.X - 36.f - My.X * C - Pad * 2;
	float Y = Top + 44.f;
	for (int32 i = 0; i < 2; ++i)
	{
		Y += 24.f;
		Layout.Slot[i] = FBox2D(FVector2D(RightX + Pad, Y), FVector2D(RightX + Pad + My.X * C, Y + 2 * C));
		Y += 2 * C + 6.f;
	}
	Y += 30.f;
	Layout.Backpack = FBox2D(FVector2D(RightX + Pad, Y), FVector2D(RightX + Pad + My.X * C, Y + My.Y * C));
	Layout.RightPanel = FBox2D(FVector2D(RightX, Top), FVector2D(RightX + My.X * C + Pad * 2, Layout.Backpack.Max.Y + Pad + 8.f));
	return Layout;
}

UAshfallInventoryComponent* UAshfallInventoryWidget::ContainerOf(EAshfallZone Zone) const
{
	const UAshfallInteractionComponent* Source = Interaction.Get();
	if (!Source || Zone == EAshfallZone::None)
	{
		return nullptr;
	}
	return Zone == EAshfallZone::Other ? Source->GetOtherSide() : Source->GetBackpack();
}

EAshfallZone UAshfallInventoryWidget::ZoneAt(const FLayout& Layout, const FVector2D& At) const
{
	if (Layout.Other.IsInside(At))
	{
		return EAshfallZone::Other;
	}
	if (Layout.Backpack.IsInside(At))
	{
		return EAshfallZone::Backpack;
	}
	if (Layout.Slot[0].IsInside(At))
	{
		return EAshfallZone::Slot0;
	}
	return Layout.Slot[1].IsInside(At) ? EAshfallZone::Slot1 : EAshfallZone::None;
}

FVector2D UAshfallInventoryWidget::CellCenter(EAshfallZone Zone, const FIntPoint& Cell) const
{
	const FLayout Layout = MakeLayout(LastSize);
	if (Zone == EAshfallZone::Slot0 || Zone == EAshfallZone::Slot1)
	{
		return Layout.Slot[Zone == EAshfallZone::Slot1 ? 1 : 0].GetCenter();
	}
	const FVector2D Origin = Zone == EAshfallZone::Other ? Layout.Other.Min : Layout.Backpack.Min;
	return Origin + FVector2D(Cell.X + 0.5f, Cell.Y + 0.5f) * Layout.Cell;
}

FAshfallItemRef UAshfallInventoryWidget::ItemAt(const FLayout& Layout, const FVector2D& At, FBox2D* OutRect) const
{
	FAshfallItemRef Ref;
	const EAshfallZone Zone = ZoneAt(Layout, At);
	UAshfallInventoryComponent* Container = ContainerOf(Zone);
	if (!Container)
	{
		return Ref;
	}
	if (Zone == EAshfallZone::Slot0 || Zone == EAshfallZone::Slot1)
	{
		const int32 Index = Zone == EAshfallZone::Slot1 ? 1 : 0;
		if (Container->GetSlot(Index).IsValid())
		{
			Ref.Container = Container;
			Ref.Slot = Index;
			if (OutRect)
			{
				*OutRect = Layout.Slot[Index];
			}
		}
		return Ref;
	}
	const FVector2D Origin = Zone == EAshfallZone::Other ? Layout.Other.Min : Layout.Backpack.Min;
	const FVector2D Local = (At - Origin) / Layout.Cell;
	if (const FAshfallItemStack* Stack = Container->FindAt(FIntPoint(FMath::FloorToInt32(Local.X), FMath::FloorToInt32(Local.Y))))
	{
		Ref.Container = Container;
		Ref.Id = Stack->Id;
		if (OutRect)
		{
			const FVector2D Min = Origin + FVector2D(Stack->Cell.X, Stack->Cell.Y) * Layout.Cell;
			*OutRect = FBox2D(Min, Min + FVector2D(Stack->Footprint().X, Stack->Footprint().Y) * Layout.Cell);
		}
	}
	return Ref;
}

UAshfallInventoryWidget::FTarget UAshfallInventoryWidget::TargetAt(const FLayout& Layout, const FVector2D& At) const
{
	FTarget Target;
	Target.Zone = ZoneAt(Layout, At);
	UAshfallInventoryComponent* Container = ContainerOf(Target.Zone);
	if (!bDragging || !DraggedStack.IsValid())
	{
		return Target;
	}
	if (!Container)
	{
		// anywhere that is not a panel means: let go of it
		Target.bDrop = !Layout.LeftPanel.IsInside(At) && !Layout.RightPanel.IsInside(At);
		Target.bValid = Target.bDrop;
		return Target;
	}
	if (Target.Zone == EAshfallZone::Slot0 || Target.Zone == EAshfallZone::Slot1)
	{
		Target.bValid = DraggedStack.Item->IsWeapon();
		return Target;
	}
	const FVector2D Origin = Target.Zone == EAshfallZone::Other ? Layout.Other.Min : Layout.Backpack.Min;
	const FVector2D Corner = (At - Origin) / Layout.Cell - Grab;
	const FIntPoint Size = DraggedStack.Footprint();
	Target.Cell = FIntPoint(FMath::Clamp(FMath::RoundToInt32(Corner.X), 0, FMath::Max(0, Container->GridSize.X - Size.X)),
		FMath::Clamp(FMath::RoundToInt32(Corner.Y), 0, FMath::Max(0, Container->GridSize.Y - Size.Y)));

	// a stack under the cursor takes the pieces
	const FVector2D Under = (At - Origin) / Layout.Cell;
	const FAshfallItemStack* Other = Container->FindAt(FIntPoint(FMath::FloorToInt32(Under.X), FMath::FloorToInt32(Under.Y)));
	const bool bSelf = Dragged.Container == Container && Dragged.Slot == INDEX_NONE && Other && Other->Id == Dragged.Id;
	if (Other && !bSelf && Other->Item == DraggedStack.Item && Other->Count < DraggedStack.Item->MaxStack)
	{
		Target.Cell = Other->Cell;
		Target.bValid = true;
		return Target;
	}
	const int32 Ignore = Dragged.Container == Container && Dragged.Slot == INDEX_NONE ? Dragged.Id : 0;
	Target.bValid = Container->IsFree(Target.Cell, Size, Ignore);
	return Target;
}

// ---------------------------------------------------------------------------------------------- pointer
void UAshfallInventoryWidget::PointerDown(const FVector2D& At, bool bQuick)
{
	UAshfallInteractionComponent* Source = Interaction.Get();
	if (!Source)
	{
		return;
	}
	Mouse = PressedAt = At;
	const FLayout Layout = MakeLayout(LastSize);
	FBox2D Rect(ForceInit);
	const FAshfallItemRef Ref = ItemAt(Layout, At, &Rect);
	if (!Ref.IsValid())
	{
		return;
	}
	if (bQuick)
	{
		Source->QuickMove(Ref);
		return;
	}
	Dragged = Ref;
	DraggedStack = Ref.Get();
	DraggedStack.bRotated = Ref.Slot == INDEX_NONE && DraggedStack.bRotated;
	// keep hold of it where it was touched
	const FVector2D Share((At.X - Rect.Min.X) / Rect.GetSize().X, (At.Y - Rect.Min.Y) / Rect.GetSize().Y);
	Grab = FVector2D(Share.X * DraggedStack.Footprint().X, Share.Y * DraggedStack.Footprint().Y);
	bDragging = true;
}

void UAshfallInventoryWidget::PointerMove(const FVector2D& At)
{
	Mouse = At;
}

void UAshfallInventoryWidget::PointerUp(const FVector2D& At)
{
	UAshfallInteractionComponent* Source = Interaction.Get();
	Mouse = At;
	if (!bDragging || !Source)
	{
		return;
	}
	const FLayout Layout = MakeLayout(LastSize);
	const FTarget Target = TargetAt(Layout, At);
	bDragging = false;
	if (!Target.bValid || !Dragged.IsValid())
	{
		return;
	}
	if (Target.bDrop)
	{
		Source->DropToGround(Dragged);
	}
	else if (Target.Zone == EAshfallZone::Slot0 || Target.Zone == EAshfallZone::Slot1)
	{
		Source->MoveToSlot(Dragged, Target.Zone == EAshfallZone::Slot1 ? 1 : 0);
	}
	else
	{
		Source->MoveToCell(Dragged, ContainerOf(Target.Zone), Target.Cell, DraggedStack.bRotated);
	}
}

void UAshfallInventoryWidget::UsePressed(const FVector2D& At)
{
	if (UAshfallInteractionComponent* Source = Interaction.Get(); Source && !bDragging)
	{
		const FAshfallItemRef Ref = ItemAt(MakeLayout(LastSize), At);
		if (Ref.IsValid())
		{
			Source->Use(Ref);
		}
	}
}

void UAshfallInventoryWidget::RotatePressed()
{
	if (bDragging)
	{
		DraggedStack.bRotated = !DraggedStack.bRotated;
		Grab = FVector2D(Grab.Y, Grab.X);
		return;
	}
	if (UAshfallInteractionComponent* Source = Interaction.Get())
	{
		const FAshfallItemRef Ref = ItemAt(MakeLayout(LastSize), Mouse);
		if (Ref.IsValid())
		{
			Source->Rotate(Ref);
		}
	}
}

void UAshfallInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	LastSize = MyGeometry.GetLocalSize();
}

FReply UAshfallInventoryWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D At = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		UsePressed(At);
		return FReply::Handled();
	}
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		PointerDown(At, Event.IsControlDown() || Event.IsShiftDown());
		return FReply::Handled().CaptureMouse(TakeWidget()).SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	}
	return FReply::Handled();
}

FReply UAshfallInventoryWidget::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDragging = false;
		PointerDown(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), true);
	}
	return FReply::Handled();
}

FReply UAshfallInventoryWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		PointerUp(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Handled();
}

FReply UAshfallInventoryWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	PointerMove(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	return FReply::Handled();
}

FReply UAshfallInventoryWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	UAshfallInteractionComponent* Source = Interaction.Get();
	if (!Source || Event.IsRepeat())
	{
		return FReply::Handled();
	}
	const FKey Key = Event.GetKey();
	if (Key == Source->InventoryKey || Key == Source->GamepadInventoryKey || Key == EKeys::Escape || Key == EKeys::I)
	{
		bDragging = false;
		Source->Close();
	}
	else if (Key == EKeys::R)
	{
		RotatePressed();
	}
	else if (Key == Source->InteractKey)
	{
		const FAshfallItemRef Ref = ItemAt(MakeLayout(LastSize), Mouse);
		if (Ref.IsValid() && !bDragging)
		{
			Source->QuickMove(Ref);
		}
	}
	return FReply::Handled();
}

// ---------------------------------------------------------------------------------------------- drawing
const FSlateBrush* UAshfallInventoryWidget::IconBrush(UTexture2D* Texture) const
{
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

int32 UAshfallInventoryWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallInteractionComponent* Source = Interaction.Get();
	UAshfallInventoryComponent* Mine = ContainerOf(EAshfallZone::Backpack);
	UAshfallInventoryComponent* Theirs = ContainerOf(EAshfallZone::Other);
	if (!Source || !Mine || !Theirs)
	{
		return LayerId;
	}
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FLayout Layout = MakeLayout(Size);
	const float C = Layout.Cell;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	auto Box = [&](const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), White, ESlateDrawEffect::None, Color);
	};
	auto Frame = [&](const FBox2D& Rect, const FLinearColor& Color, float Width, int32 Layer)
	{
		Box(Rect.Min, FVector2D(Rect.GetSize().X, Width), Color, Layer);
		Box(FVector2D(Rect.Min.X, Rect.Max.Y - Width), FVector2D(Rect.GetSize().X, Width), Color, Layer);
		Box(Rect.Min, FVector2D(Width, Rect.GetSize().Y), Color, Layer);
		Box(FVector2D(Rect.Max.X - Width, Rect.Min.Y), FVector2D(Width, Rect.GetSize().Y), Color, Layer);
	};
	// Anchor 0: Position is the left edge, 1: the right edge, 0.5: the middle
	auto Text = [&](const FString& String, int32 FontSize, const FVector2D& Position, float Anchor, const FLinearColor& Color,
		int32 Layer, const ANSICHAR* Weight = "Bold")
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Weight, FontSize);
		const FVector2D Extent = Measure->Measure(String, Font);
		FSlateDrawElement::MakeText(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position - FVector2D(Extent.X * Anchor, 0))), String,
			Font, ESlateDrawEffect::None, Color);
	};

	auto Grid = [&](const FBox2D& Rect, const FIntPoint& Cells, bool bFloor)
	{
		for (int32 Y = 0; Y < Cells.Y; ++Y)
		{
			for (int32 X = 0; X < Cells.X; ++X)
			{
				const FVector2D At = Rect.Min + FVector2D(X, Y) * C;
				Box(At + FVector2D(1, 1), FVector2D(C - 2, C - 2), bFloor ? FloorCellColor : CellColor, LayerId + 3);
				if (bFloor)
				{
					// corner ticks: reads as markings on a floor
					for (const FVector2D Corner : { FVector2D(4, 4), FVector2D(C - 11, C - 6) })
					{
						Box(At + Corner, FVector2D(7, 2), FloorMarkColor, LayerId + 4);
					}
				}
			}
		}
		Frame(Rect.ExpandBy(1.f), EdgeColor, 1.f, LayerId + 4);
	};

	auto Item = [&](const FAshfallItemStack& Stack, const FBox2D& Rect, int32 Layer, float Alpha, bool bTurned)
	{
		const UAshfallItemDefinition* Definition = Stack.Item;
		FLinearColor Back = Definition->Tint;
		Back.A = Alpha;
		Box(Rect.Min + FVector2D(2, 2), Rect.GetSize() - FVector2D(4, 4), Back, Layer);
		Frame(Rect.ExpandBy(-2.f), FLinearColor(0.17f, 0.17f, 0.16f, Alpha), 1.f, Layer + 1);
		if (Definition->Icon)
		{
			// the picture keeps its shape: fit it, turned by a quarter if the item is
			const FVector2D Cells(Definition->Size.X, Definition->Size.Y);
			const FVector2D Room = Rect.GetSize() - FVector2D(8, 8);
			const FVector2D Fit = bTurned ? FVector2D(Room.Y, Room.X) : Room;
			const float Scale = FMath::Min(Fit.X / Cells.X, Fit.Y / Cells.Y);
			const FVector2D Picture = Cells * Scale;
			const FPaintGeometry Geometry = AllottedGeometry.ToPaintGeometry(Picture,
				FSlateLayoutTransform(Rect.GetCenter() - Picture * 0.5));
			FSlateDrawElement::MakeRotatedBox(OutDrawElements, Layer + 2, Geometry, IconBrush(Definition->Icon),
				ESlateDrawEffect::None, bTurned ? UE_HALF_PI : 0.f, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement,
				FLinearColor(1.f, 1.f, 1.f, Alpha));
		}
		Text(Definition->ShortName.ToString(), 8, Rect.Min + FVector2D(6, 4), 0.f, FLinearColor(0.8f, 0.78f, 0.7f, Alpha), Layer + 3);
		FString Corner;
		if (Definition->IsWeapon())
		{
			Corner = FString::Printf(TEXT("%d/%d"), FMath::Max(Stack.Loaded, 0), Definition->Weapon->MagazineSize);
		}
		else if (Definition->MaxStack > 1)
		{
			Corner = FString::FromInt(Stack.Count);
		}
		if (!Corner.IsEmpty())
		{
			Text(Corner, 9, FVector2D(Rect.Max.X - 6, Rect.Max.Y - 19), 1.f, FLinearColor(1.f, 1.f, 1.f, Alpha), Layer + 3);
		}
	};

	// ---- darken the sides, leave the middle for the character
	const int32 Bands = 24;
	for (int32 i = 0; i < Bands; ++i)
	{
		const float Alpha = 0.55f * FMath::Square(1.f - float(i) / Bands);
		const float Width = Size.X * 0.34f / Bands;
		Box(FVector2D(i * Width, 0), FVector2D(Width, Size.Y), FLinearColor(0.f, 0.f, 0.f, Alpha), LayerId + 1);
		Box(FVector2D(Size.X - (i + 1) * Width, 0), FVector2D(Width, Size.Y), FLinearColor(0.f, 0.f, 0.f, Alpha), LayerId + 1);
	}
	for (const FBox2D& Panel : { Layout.LeftPanel, Layout.RightPanel })
	{
		Box(Panel.Min, Panel.GetSize(), PanelColor, LayerId + 2);
		Frame(Panel, EdgeColor, 1.f, LayerId + 3);
		Box(Panel.Min, FVector2D(Panel.GetSize().X, 3), AccentColor, LayerId + 4);
	}

	// ---- headers
	Text(Source->GetOtherSideName().ToString().ToUpper(), 15, Layout.LeftPanel.Min + FVector2D(16, 14), 0.f, TextColor, LayerId + 5);
	Text(Source->IsSearching() ? TEXT("searching") : TEXT("within reach"), 9,
		FVector2D(Layout.LeftPanel.Max.X - 16, Layout.LeftPanel.Min.Y + 20), 1.f, DimColor, LayerId + 5);
	Text(TEXT("INVENTORY"), 15, Layout.RightPanel.Min + FVector2D(16, 14), 0.f, TextColor, LayerId + 5);
	FString Status = FString::Printf(TEXT("%.1f kg"), Mine->GetWeight());
	if (const UAshfallHealthComponent* Health = Mine->GetOwner()->FindComponentByClass<UAshfallHealthComponent>())
	{
		Status = FString::Printf(TEXT("HP %d     %s"), FMath::CeilToInt32(Health->GetHealth()), *Status);
	}
	Text(Status, 10, FVector2D(Layout.RightPanel.Max.X - 16, Layout.RightPanel.Min.Y + 19), 1.f, AccentColor, LayerId + 5);

	// ---- grids
	Grid(Layout.Other, Theirs->GridSize, !Source->IsSearching());
	Grid(Layout.Backpack, Mine->GridSize, false);
	Text(TEXT("BACKPACK"), 9, FVector2D(Layout.Backpack.Min.X, Layout.Backpack.Min.Y - 18), 0.f, DimColor, LayerId + 5);
	for (int32 i = 0; i < 2; ++i)
	{
		const FBox2D& Rect = Layout.Slot[i];
		Box(Rect.Min, Rect.GetSize(), CellColor, LayerId + 3);
		Frame(Rect.ExpandBy(1.f), EdgeColor, 1.f, LayerId + 4);
		Text(FString::Printf(TEXT("WEAPON %d"), i + 1), 9, FVector2D(Rect.Min.X, Rect.Min.Y - 18), 0.f, DimColor, LayerId + 5);
		const FAshfallItemStack& Stack = Mine->GetSlot(i);
		if (!Stack.IsValid())
		{
			Text(TEXT("empty"), 10, Rect.GetCenter() - FVector2D(0, 8), 0.5f, DimColor, LayerId + 5, "Regular");
		}
		else if (!(bDragging && Dragged.Container == Mine && Dragged.Slot == i))
		{
			Item(Stack, Rect, LayerId + 6, 1.f, false);
		}
	}

	// ---- items
	for (const TPair<UAshfallInventoryComponent*, FBox2D>& Side : { TPair<UAshfallInventoryComponent*, FBox2D>(Theirs, Layout.Other),
		TPair<UAshfallInventoryComponent*, FBox2D>(Mine, Layout.Backpack) })
	{
		for (const FAshfallItemStack& Stack : Side.Key->GetItems())
		{
			const FVector2D Min = Side.Value.Min + FVector2D(Stack.Cell.X, Stack.Cell.Y) * C;
			const FBox2D Rect(Min, Min + FVector2D(Stack.Footprint().X, Stack.Footprint().Y) * C);
			const bool bGhost = bDragging && Dragged.Container == Side.Key && Dragged.Slot == INDEX_NONE && Dragged.Id == Stack.Id;
			Item(Stack, Rect, LayerId + 6, bGhost ? 0.25f : 1.f, Stack.bRotated);
		}
	}

	// ---- the key hints
	Text(TEXT("Drag: move      R: rotate      Ctrl+Click: send across      Right click: use / equip      Drag to the middle: drop      Tab: close"),
		10, FVector2D(Size.X * 0.5, Size.Y - 34), 0.5f, TextColor, LayerId + 12);

	// ---- the dragged item and where it would go
	if (bDragging && DraggedStack.IsValid())
	{
		const FTarget Target = TargetAt(Layout, Mouse);
		const FLinearColor Good(0.05f, 0.5f, 0.09f, 0.45f), Bad(0.6f, 0.03f, 0.02f, 0.45f);
		const FVector2D Extent = FVector2D(DraggedStack.Footprint().X, DraggedStack.Footprint().Y) * C;
		if (Target.Zone == EAshfallZone::Slot0 || Target.Zone == EAshfallZone::Slot1)
		{
			const FBox2D& Rect = Layout.Slot[Target.Zone == EAshfallZone::Slot1 ? 1 : 0];
			Box(Rect.Min, Rect.GetSize(), Target.bValid ? Good : Bad, LayerId + 11);
		}
		else if (Target.Zone != EAshfallZone::None)
		{
			const FVector2D Origin = Target.Zone == EAshfallZone::Other ? Layout.Other.Min : Layout.Backpack.Min;
			Box(Origin + FVector2D(Target.Cell.X, Target.Cell.Y) * C, Extent, Target.bValid ? Good : Bad, LayerId + 11);
		}
		const FVector2D Min = Mouse - FVector2D(Grab.X, Grab.Y) * C;
		Item(DraggedStack, FBox2D(Min, Min + Extent), LayerId + 13, 0.9f, DraggedStack.bRotated);
		if (Target.bDrop)
		{
			Text(TEXT("drop on the ground"), 11, Mouse + FVector2D(0, Extent.Y * 0.5 + 14), 0.5f, AccentColor, LayerId + 17);
		}
	}
	else
	{
		// ---- tooltip
		FBox2D Rect(ForceInit);
		const FAshfallItemRef Ref = ItemAt(Layout, Mouse, &Rect);
		const FAshfallItemStack Stack = Ref.Get();
		if (Stack.IsValid())
		{
			Frame(Rect, AccentColor, 2.f, LayerId + 11);
			const FString Name = Stack.Item->DisplayName.ToString();
			const FString About = Stack.Item->Description.ToString();
			const FString Facts = FString::Printf(TEXT("%dx%d cells    %.2f kg%s"), Stack.Item->Size.X, Stack.Item->Size.Y,
				Stack.Item->Weight * Stack.Count, Stack.Item->GetEffectAmount(EAshfallItemStat::Health) > 0.f ? TEXT("    right click: use") : TEXT(""));
			const float Width = FMath::Max3(Measure->Measure(Name, FCoreStyle::GetDefaultFontStyle("Bold", 11)).X,
				Measure->Measure(About, FCoreStyle::GetDefaultFontStyle("Regular", 9)).X,
				Measure->Measure(Facts, FCoreStyle::GetDefaultFontStyle("Regular", 9)).X) + 20.f;
			FVector2D At = Mouse + FVector2D(18, 14);
			At.X = FMath::Min(At.X, Size.X - Width - 8);
			At.Y = FMath::Min(At.Y, Size.Y - 78.0);
			Box(At, FVector2D(Width, 68), FLinearColor(0.002f, 0.002f, 0.003f, 0.97f), LayerId + 14);
			Frame(FBox2D(At, At + FVector2D(Width, 68)), EdgeColor, 1.f, LayerId + 15);
			Text(Name, 11, At + FVector2D(10, 6), 0.f, FLinearColor::White, LayerId + 16);
			Text(About, 9, At + FVector2D(10, 28), 0.f, TextColor, LayerId + 16, "Regular");
			Text(Facts, 9, At + FVector2D(10, 46), 0.f, AccentColor, LayerId + 16, "Regular");
		}
	}
	return LayerId + 18;
}
