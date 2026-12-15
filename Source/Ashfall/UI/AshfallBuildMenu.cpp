#include "UI/AshfallBuildMenu.h"

#include "Building/AshfallBuildPieceDefinition.h"
#include "Building/AshfallBuildingComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr double PanelWidth = 820.0;
	constexpr double PanelHeight = 480.0;
	constexpr double Margin = 16.0;
	constexpr double HeaderHeight = 54.0;
	constexpr double TabWidth = 170.0;
	constexpr double TabHeight = 44.0;
	constexpr double TabGap = 6.0;
	constexpr double TileGap = 12.0;
	constexpr double TileHeight = 150.0;
	constexpr int32 TileColumns = 3;

	const FLinearColor Gold(0.85f, 0.75f, 0.35f);
	const FLinearColor Dim(0.62f, 0.62f, 0.65f);
	const FLinearColor Bad(1.f, 0.4f, 0.32f);
	const FLinearColor Good(0.55f, 0.9f, 0.55f);

	/** "Item.Tools.Hammer" -> "Hammer" */
	FString ToolName(const FGameplayTag& Tag)
	{
		FString Name = Tag.ToString();
		int32 Dot = INDEX_NONE;
		return Name.FindLastChar(TEXT('.'), Dot) ? Name.Mid(Dot + 1) : Name;
	}
}

UAshfallBuildMenu::UAshfallBuildMenu(const FObjectInitializer& Initializer) : Super(Initializer)
{
	SetIsFocusable(true);   // has to be set here: the widget is built (and focused) before NativeConstruct runs
	SetVisibilityInternal(ESlateVisibility::Visible);   // takes the mouse everywhere
}

void UAshfallBuildMenu::NativeConstruct()
{
	Super::NativeConstruct();
	Collect();
	// open on the tab of the piece last used
	if (const UAshfallBuildingComponent* Body = Building.Get())
	{
		for (int32 Tab = 0; Tab < TabPieces.Num(); ++Tab)
		{
			if (TabPieces[Tab].Contains(Body->GetSelectedIndex()))
			{
				OpenTab = Tab;
			}
		}
	}
}

void UAshfallBuildMenu::Collect()
{
	TabNames.Reset();
	TabPieces.Reset();
	Pieces.Reset();
	UAshfallBuildingComponent::ListPieces(Pieces);
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		if (!Pieces[Index])
		{
			continue;
		}
		const FText Tab = Pieces[Index]->GetMenuCategory();
		int32 TabIndex = TabNames.IndexOfByPredicate([&Tab](const FText& Other) { return Other.EqualTo(Tab); });
		if (TabIndex == INDEX_NONE)
		{
			TabIndex = TabNames.Add(Tab);
			TabPieces.AddDefaulted();
		}
		TabPieces[TabIndex].Add(Index);
	}
}

UAshfallBuildMenu::FLayout UAshfallBuildMenu::MakeLayout(const FVector2D& Size) const
{
	FLayout Layout;
	const FVector2D PanelSize(FMath::Min(PanelWidth, Size.X - 20.0), FMath::Min(PanelHeight, Size.Y - 20.0));
	const FVector2D PanelAt = (Size - PanelSize) * 0.5;
	Layout.Panel = FBox2D(PanelAt, PanelAt + PanelSize);
	const double TabsTop = PanelAt.Y + HeaderHeight + Margin;
	for (int32 Tab = 0; Tab < TabNames.Num(); ++Tab)
	{
		const FVector2D At(PanelAt.X + Margin, TabsTop + Tab * (TabHeight + TabGap));
		Layout.Tabs.Add(FBox2D(At, At + FVector2D(TabWidth, TabHeight)));
	}
	if (TabPieces.IsValidIndex(OpenTab))
	{
		const double AreaLeft = PanelAt.X + Margin + TabWidth + Margin;
		const double AreaWidth = PanelAt.X + PanelSize.X - Margin - AreaLeft;
		const double TileWidth = (AreaWidth - TileGap * (TileColumns - 1)) / TileColumns;
		int32 Place = 0;
		for (const int32 Index : TabPieces[OpenTab])
		{
			const FVector2D At(AreaLeft + (Place % TileColumns) * (TileWidth + TileGap), TabsTop + (Place / TileColumns) * (TileHeight + TileGap));
			FTile Tile;
			Tile.Index = Index;
			Tile.Piece = Pieces[Index];
			Tile.Box = FBox2D(At, At + FVector2D(TileWidth, TileHeight));
			Layout.Tiles.Add(Tile);
			++Place;
		}
	}
	return Layout;
}

void UAshfallBuildMenu::CloseMenu() const
{
	if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer()))
	{
		Controller->CloseBuildMenu();
	}
}

void UAshfallBuildMenu::Choose(int32 Index)
{
	if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer()))
	{
		Controller->ChooseBuildPiece(Index);   // closes this menu
	}
}

FReply UAshfallBuildMenu::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Mouse = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	return FReply::Handled();
}

FReply UAshfallBuildMenu::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Mouse = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	const FLayout Layout = MakeLayout(Geometry.GetLocalSize());
	if (Event.GetEffectingButton() == EKeys::RightMouseButton || !Layout.Panel.IsInside(Mouse))
	{
		CloseMenu();
		return FReply::Handled();
	}
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	for (int32 Tab = 0; Tab < Layout.Tabs.Num(); ++Tab)
	{
		if (Layout.Tabs[Tab].IsInside(Mouse))
		{
			OpenTab = Tab;
			return FReply::Handled();
		}
	}
	for (const FTile& Tile : Layout.Tiles)
	{
		if (Tile.Box.IsInside(Mouse))
		{
			Choose(Tile.Index);
			return FReply::Handled();
		}
	}
	return FReply::Handled();
}

FReply UAshfallBuildMenu::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::B || Key == EKeys::Tab)
	{
		CloseMenu();
	}
	else if ((Key == EKeys::Q || Key == EKeys::A || Key == EKeys::Left) && TabNames.Num() > 0)
	{
		OpenTab = (OpenTab + TabNames.Num() - 1) % TabNames.Num();
	}
	else if ((Key == EKeys::E || Key == EKeys::D || Key == EKeys::Right) && TabNames.Num() > 0)
	{
		OpenTab = (OpenTab + 1) % TabNames.Num();
	}
	return FReply::Handled();   // nothing else gets through while the menu is open
}

int32 UAshfallBuildMenu::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallBuildingComponent* Body = Building.Get();
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Bold = FCoreStyle::GetDefaultFontStyle("Bold", 14);
	const FSlateFontInfo Normal = FCoreStyle::GetDefaultFontStyle("Regular", 12);
	const FSlateFontInfo Title = FCoreStyle::GetDefaultFontStyle("Bold", 20);

	auto Box = [&](const FBox2D& Area, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(Area.GetSize(), FSlateLayoutTransform(Area.Min)),
			White, ESlateDrawEffect::None, Color);
	};
	auto Text = [&](const FString& Line, const FVector2D& At, const FSlateFontInfo& Font, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(Measure->Measure(Line, Font), FSlateLayoutTransform(At)),
			Line, Font, ESlateDrawEffect::None, Color);
	};

	const FLayout Layout = MakeLayout(Size);
	Box(FBox2D(FVector2D::ZeroVector, Size), FLinearColor(0.f, 0.f, 0.f, 0.45f), LayerId + 1);   // darkens the world
	Box(Layout.Panel, FLinearColor(0.02f, 0.02f, 0.025f, 0.94f), LayerId + 2);
	Box(FBox2D(Layout.Panel.Min, FVector2D(Layout.Panel.Max.X, Layout.Panel.Min.Y + 3.0)), Gold, LayerId + 3);
	Text(TEXT("BUILD"), Layout.Panel.Min + FVector2D(Margin, 14.0), Title, Gold, LayerId + 4);
	const FString Hint = TEXT("[Click] choose   [Q / E] tab   [Esc] close");
	Text(Hint, FVector2D(Layout.Panel.Max.X - Margin - Measure->Measure(Hint, Normal).X, Layout.Panel.Min.Y + 20.0), Normal, Dim, LayerId + 4);

	for (int32 Tab = 0; Tab < Layout.Tabs.Num(); ++Tab)
	{
		const bool bOpen = Tab == OpenTab;
		const bool bHover = Layout.Tabs[Tab].IsInside(Mouse);
		Box(Layout.Tabs[Tab], bOpen ? FLinearColor(0.2f, 0.17f, 0.08f, 1.f) : (bHover ? FLinearColor(0.12f, 0.12f, 0.14f, 1.f) : FLinearColor(0.07f, 0.07f, 0.08f, 1.f)), LayerId + 4);
		if (bOpen)
		{
			Box(FBox2D(Layout.Tabs[Tab].Min, FVector2D(Layout.Tabs[Tab].Min.X + 4.0, Layout.Tabs[Tab].Max.Y)), Gold, LayerId + 5);
		}
		const FString Name = TabNames[Tab].ToString();
		Text(Name, Layout.Tabs[Tab].Min + FVector2D(18.0, (TabHeight - Measure->Measure(Name, Bold).Y) * 0.5), Bold, bOpen ? Gold : FLinearColor::White, LayerId + 6);
	}

	for (const FTile& Tile : Layout.Tiles)
	{
		if (!Tile.Piece)
		{
			continue;
		}
		const bool bHover = Tile.Box.IsInside(Mouse);
		const bool bCurrent = Body && Body->IsBuilding() && Body->GetSelectedIndex() == Tile.Index;
		const bool bTool = !Body || Body->CarriesTool(*Tile.Piece);
		bool bAffordable = true;
		for (const FAshfallBuildCost& Cost : Tile.Piece->Cost)
		{
			bAffordable &= !Cost.Item || (Body && Body->CountCarried(Cost.Item) >= Cost.Count);
		}
		const bool bReady = bTool && bAffordable;
		Box(Tile.Box, bHover ? FLinearColor(0.17f, 0.15f, 0.08f, 1.f) : FLinearColor(0.07f, 0.07f, 0.08f, 1.f), LayerId + 4);
		if (bCurrent || bHover)
		{
			const FLinearColor Edge = bCurrent ? Gold : FLinearColor(0.5f, 0.45f, 0.25f);
			Box(FBox2D(Tile.Box.Min, FVector2D(Tile.Box.Max.X, Tile.Box.Min.Y + 2.0)), Edge, LayerId + 5);
			Box(FBox2D(FVector2D(Tile.Box.Min.X, Tile.Box.Max.Y - 2.0), Tile.Box.Max), Edge, LayerId + 5);
		}
		FVector2D At = Tile.Box.Min + FVector2D(12.0, 10.0);
		Text(Tile.Piece->DisplayName.ToString(), At, Bold, bReady ? FLinearColor::White : Dim, LayerId + 6);
		At.Y += 28.0;
		for (const FAshfallBuildCost& Cost : Tile.Piece->Cost)
		{
			if (!Cost.Item)
			{
				continue;
			}
			const int32 Have = Body ? Body->CountCarried(Cost.Item) : 0;
			Text(FString::Printf(TEXT("%s   %d / %d"), *Cost.Item->DisplayName.ToString(), Have, Cost.Count), At, Normal, Have >= Cost.Count ? Good : Bad, LayerId + 6);
			At.Y += 19.0;
		}
		if (Tile.Piece->ToolTag.IsValid())
		{
			Text(FString::Printf(TEXT("Tool: %s"), *ToolName(Tile.Piece->ToolTag)), At, Normal, bTool ? Dim : Bad, LayerId + 6);
		}
	}
	return LayerId + 7;
}
