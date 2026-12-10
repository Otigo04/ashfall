#include "UI/AshfallMoodleWidget.h"
#include "Survival/AshfallSurvivalStatsComponent.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

int32 UAshfallMoodleWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UAshfallSurvivalStatsComponent* Source = Stats.Get();
	if (!Source)
	{
		return LayerId;
	}

	static constexpr EAshfallItemStat Order[] = {
		EAshfallItemStat::Health, EAshfallItemStat::Hunger, EAshfallItemStat::Thirst, EAshfallItemStat::Stamina };
	static constexpr double TileHeight = 30.0;
	static constexpr double TileGap = 6.0;
	static constexpr double Margin = 28.0;
	static constexpr double TilePadding = 12.0;
	static constexpr double StripeWidth = 6.0;

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	const FVector2D Size = AllottedGeometry.GetLocalSize();

	// stack grows upwards from the lower left corner
	double Y = Size.Y - Margin - TileHeight;
	TArray<FAshfallMoodleTier> Shown;
	for (const EAshfallItemStat Stat : Order)
	{
		FAshfallMoodleTier Tier;
		if (Source->GetMoodle(Stat, Tier))
		{
			Shown.Add(Tier);
		}
	}
	FAshfallMoodleTier Burden;
	if (Source->GetBurdenMoodle(Burden))
	{
		Shown.Add(Burden);
	}
	for (const FAshfallMoodleTier& Tier : Shown)
	{
		const FString Label = Tier.Label.ToString();
		const FVector2D Extent = Measure->Measure(Label, Font);
		const FVector2D At(Margin, Y);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2D(Extent.X + StripeWidth + TilePadding * 2.0, TileHeight), FSlateLayoutTransform(At)),
			White, ESlateDrawEffect::None, FLinearColor(0.006f, 0.006f, 0.008f, 0.78f));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2D(StripeWidth, TileHeight), FSlateLayoutTransform(At)),
			White, ESlateDrawEffect::None, Tier.Color);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2D(StripeWidth + TilePadding, (TileHeight - Extent.Y) * 0.5))),
			Label, Font, ESlateDrawEffect::None, FLinearColor::White);
		Y -= TileHeight + TileGap;
	}
	return LayerId + 4;
}
