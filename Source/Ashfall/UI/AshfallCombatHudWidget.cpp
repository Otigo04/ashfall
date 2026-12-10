#include "UI/AshfallCombatHudWidget.h"

#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallPlayerController.h"

#include "Camera/PlayerCameraManager.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float TickLength = 9.f;      // px, one of the four crosshair strokes
	constexpr float TickThickness = 2.f;
	constexpr float MinGap = 4.f;          // px between the center and the strokes at zero spread
	constexpr float MarkerReach = 12.f;    // px, half length of a hit marker stroke
	constexpr float MarkerGap = 5.f;
	constexpr float MarginX = 40.f;
	constexpr float MarginY = 40.f;
}

int32 UAshfallCombatHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer());
	const AAshfallCharacter* Body = Controller ? Cast<AAshfallCharacter>(Controller->GetPawn()) : nullptr;
	const UAshfallFirearmComponent* Firearm = Body ? Body->FindComponentByClass<UAshfallFirearmComponent>() : nullptr;
	if (!Firearm || !Firearm->IsWielding() || Controller->IsInventoryOpen())
	{
		return LayerId;
	}
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto Stroke = [&](const FVector2D& From, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(From)),
			White, ESlateDrawEffect::None, Color);
	};

	// crosshair: four strokes, their distance from the center is the spread cone in pixels
	const float Fov = Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle() : 90.f;
	const float HalfHeightPx = Size.X * 0.5f;
	const float Gap = MinGap + FMath::Tan(FMath::DegreesToRadians(Firearm->GetSpreadDegrees()))
		/ FMath::Max(0.1f, FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f))) * HalfHeightPx;
	const FLinearColor Crosshair(1.f, 1.f, 1.f, 0.85f);
	Stroke(Center + FVector2D(-TickThickness * 0.5f, -Gap - TickLength), FVector2D(TickThickness, TickLength), Crosshair, LayerId + 1);
	Stroke(Center + FVector2D(-TickThickness * 0.5f, Gap), FVector2D(TickThickness, TickLength), Crosshair, LayerId + 1);
	Stroke(Center + FVector2D(-Gap - TickLength, -TickThickness * 0.5f), FVector2D(TickLength, TickThickness), Crosshair, LayerId + 1);
	Stroke(Center + FVector2D(Gap, -TickThickness * 0.5f), FVector2D(TickLength, TickThickness), Crosshair, LayerId + 1);

	// hit marker: a small X that fades; red when the shot killed
	if (const float Marker = Firearm->GetHitMarkerAlpha(); Marker > 0.f)
	{
		const FLinearColor Color = Firearm->WasLastHitAKill() ? FLinearColor(1.f, 0.15f, 0.1f, Marker) : FLinearColor(1.f, 1.f, 1.f, Marker);
		for (const FVector2D& Diagonal : { FVector2D(1.f, 1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, 1.f), FVector2D(-1.f, -1.f) })
		{
			const FVector2D From = Center + Diagonal * MarkerGap;
			const FVector2D To = Center + Diagonal * MarkerReach;
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(),
				TArray<FVector2D>{ From, To }, ESlateDrawEffect::None, Color, true, 2.f);
		}
	}

	// ammunition, bottom right
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", 22);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 12);
	const FString Count = FString::Printf(TEXT("%d / %d"), Firearm->GetLoaded(), Firearm->GetReserve());
	const FString Name = Firearm->GetWielded()->DisplayName.ToString();
	const FString Status = Firearm->IsReloading() ? TEXT("Reloading") : (Firearm->GetLoaded() <= 0 ? TEXT("Empty") : TEXT(""));
	const FVector2D CountSize = Measure->Measure(Count, BigFont);
	const FVector2D NameSize = Measure->Measure(Name, SmallFont);
	const FVector2D StatusSize = Measure->Measure(Status, SmallFont);
	const FVector2D CountAt(Size.X - MarginX - CountSize.X, Size.Y - MarginY - CountSize.Y);
	const FLinearColor CountColor = Firearm->GetLoaded() <= 0 ? FLinearColor(1.f, 0.45f, 0.35f) : FLinearColor::White;
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(CountSize, FSlateLayoutTransform(CountAt)),
		Count, BigFont, ESlateDrawEffect::None, CountColor);
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
		AllottedGeometry.ToPaintGeometry(NameSize, FSlateLayoutTransform(CountAt - FVector2D(-(CountSize.X - NameSize.X), NameSize.Y + 2.f))),
		Name, SmallFont, ESlateDrawEffect::None, FLinearColor(0.85f, 0.85f, 0.85f, 0.9f));
	if (!Status.IsEmpty())
	{
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
			AllottedGeometry.ToPaintGeometry(StatusSize, FSlateLayoutTransform(CountAt + FVector2D(CountSize.X - StatusSize.X, CountSize.Y + 2.f))),
			Status, SmallFont, ESlateDrawEffect::None, FLinearColor(1.f, 0.75f, 0.35f));
	}
	return LayerId + 4;
}
