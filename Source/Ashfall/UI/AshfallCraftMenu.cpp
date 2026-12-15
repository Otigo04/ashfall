#include "UI/AshfallCraftMenu.h"

#include "Building/AshfallBuildPieceDefinition.h"
#include "Crafting/AshfallCraftingComponent.h"
#include "Crafting/AshfallRecipe.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr double PanelWidth = 780.0;
	constexpr double PanelHeight = 460.0;
	constexpr double Margin = 16.0;
	constexpr double HeaderHeight = 54.0;
	constexpr double ListWidth = 250.0;
	constexpr double RowHeight = 40.0;
	constexpr double RowGap = 5.0;
	constexpr double ButtonHeight = 44.0;

	const FLinearColor Gold(0.85f, 0.75f, 0.35f);
	const FLinearColor Dim(0.62f, 0.62f, 0.65f);
	const FLinearColor Bad(1.f, 0.4f, 0.32f);
	const FLinearColor Good(0.55f, 0.9f, 0.55f);

	FString ToolName(const FGameplayTag& Tag)
	{
		FString Name = Tag.ToString();
		int32 Dot = INDEX_NONE;
		return Name.FindLastChar(TEXT('.'), Dot) ? Name.Mid(Dot + 1) : Name;
	}
}

UAshfallCraftMenu::UAshfallCraftMenu(const FObjectInitializer& Initializer) : Super(Initializer)
{
	SetIsFocusable(true);   // set here, not in NativeConstruct: the widget is focused before that runs
	SetVisibilityInternal(ESlateVisibility::Visible);
}

void UAshfallCraftMenu::NativeConstruct()
{
	Super::NativeConstruct();
	TArray<const UAshfallRecipe*> All;
	UAshfallCraftingComponent::ListRecipes(All);
	for (const UAshfallRecipe* Recipe : All)
	{
		if (Recipe && (!Recipe->StationTag.IsValid() || Recipe->StationTag == Station))
		{
			Recipes.Add(Recipe);
		}
	}
}

void UAshfallCraftMenu::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	WatchTimer += DeltaTime;
	if (WatchTimer >= 0.4f)
	{
		WatchTimer = 0.f;
		const UAshfallCraftingComponent* Body = Crafting.Get();
		if (!Body || !Body->IsNearStation(Station))
		{
			CloseMenu();   // walked away (or died): the work stops on the server by itself
		}
	}
}

UAshfallCraftMenu::FLayout UAshfallCraftMenu::MakeLayout(const FVector2D& Size) const
{
	FLayout Layout;
	const FVector2D PanelSize(FMath::Min(PanelWidth, Size.X - 20.0), FMath::Min(PanelHeight, Size.Y - 20.0));
	const FVector2D PanelAt = (Size - PanelSize) * 0.5;
	Layout.Panel = FBox2D(PanelAt, PanelAt + PanelSize);
	const double Top = PanelAt.Y + HeaderHeight + Margin;
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		const FVector2D At(PanelAt.X + Margin, Top + Index * (RowHeight + RowGap));
		Layout.Rows.Add(FBox2D(At, At + FVector2D(ListWidth, RowHeight)));
	}
	const double DetailLeft = PanelAt.X + Margin + ListWidth + Margin;
	const double DetailRight = PanelAt.X + PanelSize.X - Margin;
	const double Bottom = PanelAt.Y + PanelSize.Y - Margin;
	Layout.Button = FBox2D(FVector2D(DetailLeft, Bottom - ButtonHeight), FVector2D(DetailRight, Bottom));
	Layout.Bar = FBox2D(FVector2D(DetailLeft, Bottom - ButtonHeight - 22.0), FVector2D(DetailRight, Bottom - ButtonHeight - 10.0));
	return Layout;
}

void UAshfallCraftMenu::CloseMenu() const
{
	if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer()))
	{
		Controller->CloseCraftMenu();
	}
}

void UAshfallCraftMenu::StartOrStop()
{
	UAshfallCraftingComponent* Body = Crafting.Get();
	if (!Body)
	{
		return;
	}
	if (Body->IsCrafting())
	{
		Body->Server_CancelCraft();
	}
	else if (Recipes.IsValidIndex(Selected))
	{
		Body->Server_Craft(const_cast<UAshfallRecipe*>(Recipes[Selected]));
	}
}

FReply UAshfallCraftMenu::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Mouse = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	return FReply::Handled();
}

FReply UAshfallCraftMenu::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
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
	for (int32 Index = 0; Index < Layout.Rows.Num(); ++Index)
	{
		if (Layout.Rows[Index].IsInside(Mouse))
		{
			Selected = Index;
			return FReply::Handled();
		}
	}
	if (Layout.Button.IsInside(Mouse))
	{
		StartOrStop();
	}
	return FReply::Handled();
}

FReply UAshfallCraftMenu::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Tab)
	{
		CloseMenu();
	}
	else if ((Key == EKeys::W || Key == EKeys::Up) && Recipes.Num() > 0)
	{
		Selected = (Selected + Recipes.Num() - 1) % Recipes.Num();
	}
	else if ((Key == EKeys::S || Key == EKeys::Down) && Recipes.Num() > 0)
	{
		Selected = (Selected + 1) % Recipes.Num();
	}
	else if ((Key == EKeys::Enter || Key == EKeys::SpaceBar) && !Event.IsRepeat())
	{
		StartOrStop();
	}
	return FReply::Handled();
}

int32 UAshfallCraftMenu::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallCraftingComponent* Body = Crafting.Get();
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
	Box(FBox2D(FVector2D::ZeroVector, Size), FLinearColor(0.f, 0.f, 0.f, 0.45f), LayerId + 1);
	Box(Layout.Panel, FLinearColor(0.02f, 0.02f, 0.025f, 0.94f), LayerId + 2);
	Box(FBox2D(Layout.Panel.Min, FVector2D(Layout.Panel.Max.X, Layout.Panel.Min.Y + 3.0)), Gold, LayerId + 3);
	Text(TEXT("WORKBENCH"), Layout.Panel.Min + FVector2D(Margin, 14.0), Title, Gold, LayerId + 4);
	const FString Hint = TEXT("[Click] choose   [W / S] select   [Enter] craft   [Esc] close");
	Text(Hint, FVector2D(Layout.Panel.Max.X - Margin - Measure->Measure(Hint, Normal).X, Layout.Panel.Min.Y + 20.0), Normal, Dim, LayerId + 4);

	const UAshfallRecipe* Working = Body ? Body->GetActiveRecipe() : nullptr;
	for (int32 Index = 0; Index < Layout.Rows.Num(); ++Index)
	{
		const UAshfallRecipe* Recipe = Recipes[Index];
		const bool bOpen = Index == Selected;
		const bool bHover = Layout.Rows[Index].IsInside(Mouse);
		const bool bReady = Body && Body->Check(Recipe, true) == EAshfallCraftCheck::Ok;
		Box(Layout.Rows[Index], bOpen ? FLinearColor(0.2f, 0.17f, 0.08f, 1.f) : (bHover ? FLinearColor(0.12f, 0.12f, 0.14f, 1.f) : FLinearColor(0.07f, 0.07f, 0.08f, 1.f)), LayerId + 4);
		if (bOpen)
		{
			Box(FBox2D(Layout.Rows[Index].Min, FVector2D(Layout.Rows[Index].Min.X + 4.0, Layout.Rows[Index].Max.Y)), Gold, LayerId + 5);
		}
		const FString Name = Recipe->DisplayName.ToString();
		Text(Name, Layout.Rows[Index].Min + FVector2D(18.0, (RowHeight - Measure->Measure(Name, Bold).Y) * 0.5), Bold, bReady ? (bOpen ? Gold : FLinearColor::White) : Dim, LayerId + 6);
	}

	if (Recipes.IsEmpty())
	{
		Text(TEXT("No recipes here."), Layout.Panel.Min + FVector2D(Margin + ListWidth + Margin, HeaderHeight + Margin), Normal, Dim, LayerId + 6);
		return LayerId + 7;
	}

	const UAshfallRecipe* Open = Recipes.IsValidIndex(Selected) ? Recipes[Selected] : Recipes[0];
	FVector2D At(Layout.Button.Min.X, Layout.Panel.Min.Y + HeaderHeight + Margin);
	Text(Open->DisplayName.ToString(), At, Title, FLinearColor::White, LayerId + 6);
	At.Y += 34.0;
	if (!Open->Description.IsEmpty())
	{
		Text(Open->Description.ToString(), At, Normal, Dim, LayerId + 6);
		At.Y += 26.0;
	}
	Text(TEXT("Needs"), At, Bold, Gold, LayerId + 6);
	At.Y += 24.0;
	for (const FAshfallBuildCost& Cost : Open->Inputs)
	{
		if (!Cost.Item)
		{
			continue;
		}
		const int32 Have = Body ? Body->CountCarried(Cost.Item) : 0;
		Text(FString::Printf(TEXT("%s   %d / %d"), *Cost.Item->DisplayName.ToString(), Have, Cost.Count), At + FVector2D(10.0, 0.0), Normal, Have >= Cost.Count ? Good : Bad, LayerId + 6);
		At.Y += 20.0;
	}
	if (Open->ToolTag.IsValid())
	{
		const bool bTool = !Body || Body->Check(Open, true) != EAshfallCraftCheck::NoTool;
		Text(FString::Printf(TEXT("Tool: %s"), *ToolName(Open->ToolTag)), At + FVector2D(10.0, 0.0), Normal, bTool ? Dim : Bad, LayerId + 6);
		At.Y += 20.0;
	}
	At.Y += 8.0;
	Text(FString::Printf(TEXT("Makes %d x %s   (%.0f s)"), Open->OutputCount, Open->OutputItem ? *Open->OutputItem->DisplayName.ToString() : TEXT("?"), Open->CraftSeconds), At, Bold, FLinearColor::White, LayerId + 6);

	// progress while working
	if (Working)
	{
		Box(Layout.Bar, FLinearColor(0.1f, 0.1f, 0.12f, 1.f), LayerId + 4);
		Box(FBox2D(Layout.Bar.Min, FVector2D(Layout.Bar.Min.X + Layout.Bar.GetSize().X * Body->GetProgress(), Layout.Bar.Max.Y)), Gold, LayerId + 5);
		Text(FString::Printf(TEXT("Making %s ..."), *Working->DisplayName.ToString()), FVector2D(Layout.Bar.Min.X, Layout.Bar.Min.Y - 22.0), Normal, Gold, LayerId + 6);
	}

	const EAshfallCraftCheck Result = Body ? Body->Check(Open) : EAshfallCraftCheck::CannotAct;
	const bool bWorking = Working != nullptr;
	const bool bCan = bWorking || Result == EAshfallCraftCheck::Ok;
	const bool bHoverButton = Layout.Button.IsInside(Mouse);
	Box(Layout.Button, bCan ? (bHoverButton ? FLinearColor(0.32f, 0.26f, 0.1f, 1.f) : FLinearColor(0.2f, 0.17f, 0.08f, 1.f)) : FLinearColor(0.07f, 0.07f, 0.08f, 1.f), LayerId + 4);
	const FString Label = bWorking ? TEXT("Stop") : (bCan ? TEXT("Craft") : UAshfallCraftingComponent::Describe(Result).ToString());
	Text(Label, Layout.Button.Min + FVector2D((Layout.Button.GetSize().X - Measure->Measure(Label, Bold).X) * 0.5, (ButtonHeight - Measure->Measure(Label, Bold).Y) * 0.5), Bold, bCan ? Gold : Bad, LayerId + 6);
	return LayerId + 7;
}
