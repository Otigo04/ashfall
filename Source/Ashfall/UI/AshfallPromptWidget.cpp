#include "UI/AshfallPromptWidget.h"
#include "Interaction/AshfallInteractionComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

int32 UAshfallPromptWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallInteractionComponent* Source = Interaction.Get();
	APlayerController* Controller = GetOwningPlayer();
	if (!Source || !Controller)
	{
		return LayerId;
	}
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	auto Box = [&](const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), White, ESlateDrawEffect::None, Color);
	};
	auto Text = [&](const FString& String, int32 FontSize, const FVector2D& Position, const FLinearColor& Color)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
			AllottedGeometry.ToPaintGeometry(Measure->Measure(String, Font), FSlateLayoutTransform(Position)), String, Font,
			ESlateDrawEffect::None, Color);
	};

	if (!Source->IsOpen() && Source->GetFocus())
	{
		FVector2D Screen;
		if (Controller->ProjectWorldLocationToScreen(Source->GetFocusLocation() + FVector(0.f, 0.f, 28.f), Screen))
		{
			const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(Controller), 0.01f);
			const FString Label = Source->GetFocusText().ToString();
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 13);
			const FVector2D Extent = Measure->Measure(Label, Font);
			const FVector2D At = Screen / Scale - FVector2D((Extent.X + 44.0) * 0.5, 36.0);
			Box(At, FVector2D(Extent.X + 52.0, 32.0), FLinearColor(0.006f, 0.006f, 0.008f, 0.82f), LayerId + 1);
			Box(At + FVector2D(4, 4), FVector2D(24, 24), FLinearColor(0.75f, 0.72f, 0.62f), LayerId + 2);
			Text(TEXT("F"), 13, At + FVector2D(11, 5), FLinearColor(0.01f, 0.01f, 0.01f));
			Text(Label, 13, At + FVector2D(38, 5), FLinearColor::White);
		}
	}
	const FString Notice = Source->GetNotice().ToString();
	if (!Notice.IsEmpty())
	{
		const FVector2D Extent = Measure->Measure(Notice, FCoreStyle::GetDefaultFontStyle("Bold", 14));
		const FVector2D At((Size.X - Extent.X) * 0.5, Size.Y - 96.0);
		Box(At - FVector2D(14, 6), Extent + FVector2D(28, 12), FLinearColor(0.006f, 0.006f, 0.008f, 0.8f), LayerId + 1);
		Text(Notice, 14, At, FLinearColor(0.9f, 0.86f, 0.7f));
	}
	return LayerId + 4;
}
