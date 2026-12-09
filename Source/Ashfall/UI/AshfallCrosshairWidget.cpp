#include "UI/AshfallCrosshairWidget.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"

int32 UAshfallCrosshairWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
		bParentEnabled);

	const UAshfallWeaponComponent* Component = Weapon.Get();
	const UAshfallWeaponDefinition* Definition = Component ? Component->GetWeapon() : nullptr;
	if (!Definition)
	{
		return LayerId;
	}

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5;
	const float Aim = Component->GetAimAlpha();

	auto Line = [&](const FVector2D& From, const FVector2D& To, const FLinearColor& Color, float Thickness, int32 Layer)
	{
		TArray<FVector2D> Points = { From, To };
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, Color, true, Thickness);
	};

	// ---- crosshair: left, right and bottom stroke; the gap is where the next bullet can land
	if (!Component->IsReloading())
	{
		const float Gap = FMath::Max(3.f, Component->GetSpreadRadiusPixels());
		const float Length = FMath::Lerp(21.f, 15.f, Aim);
		const float Opacity = FMath::Lerp(0.7f, 0.95f, Aim);
		const FVector2D Directions[] = { FVector2D(-1, 0), FVector2D(1, 0), FVector2D(0, 1) };
		for (const FVector2D& Direction : Directions)
		{
			const FVector2D From = Center + Direction * Gap;
			const FVector2D To = Center + Direction * (Gap + Length);
			Line(From - Direction, To + Direction, FLinearColor(0.f, 0.f, 0.f, 0.6f * Opacity), 5.f, LayerId + 1);
			Line(From, To, FLinearColor(1.f, 1.f, 1.f, Opacity), 2.5f, LayerId + 2);
		}
	}

	// ---- hit marker
	const float Hit = Component->GetHitMarkerAlpha();
	if (Hit > 0.f)
	{
		const FLinearColor Color(1.f, 0.82f, 0.3f, Hit);
		for (const FVector2D& Direction : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
		{
			Line(Center + Direction * 7.0, Center + Direction * 14.0, Color, 2.5f, LayerId + 3);
		}
	}

	// ---- kill marker: a bigger red cross that opens up
	const float Kill = Component->GetKillMarkerAlpha();
	if (Kill > 0.f)
	{
		const double In = 10.0 + (1.0 - Kill) * 14.0;
		for (const FVector2D& Direction : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
		{
			Line(Center + Direction * In, Center + Direction * (In + 12.0), FLinearColor(1.f, 0.08f, 0.04f, Kill), 4.f,
				LayerId + 3);
		}
	}

	// ---- ammo
	const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("Bold", 34);
	const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](const FString& String, const FSlateFontInfo& Font, double Right, double Top,
		const FLinearColor& Color)
	{
		const FVector2D Extent = Measure->Measure(String, Font);
		const FVector2D Position(Right - Extent.X, Top);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 4,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position + FVector2D(2, 2))), String, Font,
			ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.6f * Color.A));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 5,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), String, Font,
			ESlateDrawEffect::None, Color);
	};

	const int32 Ammo = Component->GetAmmo();
	const FLinearColor AmmoColor = Ammo <= Definition->MagazineSize / 4
		? FLinearColor(1.f, 0.35f, 0.2f, 1.f) : FLinearColor::White;
	const double Right = Size.X - 48.0;
	Text(Definition->DisplayName.ToString(), Small, Right, Size.Y - 122.0, FLinearColor(1.f, 0.82f, 0.3f, 1.f));
	Text(FString::Printf(TEXT("%d / %d"), Ammo, Component->GetReserve()), Big, Right, Size.Y - 102.0, AmmoColor);
	if (Component->IsReloading())
	{
		Text(TEXT("RELOADING"), Small, Right, Size.Y - 52.0, FLinearColor::White);
	}
	else if (Ammo == 0)
	{
		Text(TEXT("PRESS R TO RELOAD"), Small, Right, Size.Y - 52.0, AmmoColor);
	}
	else
	{
		Text(TEXT("Q SWITCH  H HOLSTER  R RELOAD  V VIEW  X SHOULDER  N AI DEBUG"), Small, Right, Size.Y - 52.0, FLinearColor(1.f, 1.f, 1.f, 0.55f));
	}
	return LayerId + 6;
}
