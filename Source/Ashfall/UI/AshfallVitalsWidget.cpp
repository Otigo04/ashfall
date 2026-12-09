#include "UI/AshfallVitalsWidget.h"
#include "Combat/AshfallHealthComponent.h"
#include "UI/AshfallVitalsComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

int32 UAshfallVitalsWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
		bParentEnabled);

	const UAshfallVitalsComponent* Component = Vitals.Get();
	const UAshfallHealthComponent* Health = Component ? Component->GetHealthComponent() : nullptr;
	APlayerController* Controller = GetOwningPlayer();
	if (!Health || !Controller)
	{
		return LayerId;
	}
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

	auto Box = [&](const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), White, ESlateDrawEffect::None, Color);
	};
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](const FString& String, int32 FontSize, const FVector2D& Position, float Anchor, const FLinearColor& Color)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
		const FVector2D Extent = Measure->Measure(String, Font);
		const FVector2D At(Position.X - Extent.X * Anchor, Position.Y);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 5,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2D(2, 2))), String, Font,
			ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.7f * Color.A));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 6,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)), String, Font, ESlateDrawEffect::None, Color);
	};

	// ---- red rim: flashes when hit, stays and pulses when health is low
	const float Share = Health->GetHealthShare();
	const float Low = FMath::Clamp((0.4f - Share) / 0.4f, 0.f, 1.f);
	const float Pulse = 0.75f + 0.25f * FMath::Sin(Component->GetWorld()->GetTimeSeconds() * 6.f);
	const float Rim = FMath::Clamp(Component->GetDamageFlash() * 0.9f + Low * 0.7f * Pulse + (Health->IsDead() ? 0.8f : 0.f), 0.f, 1.f);
	if (Rim > 0.01f)
	{
		const int32 Bands = 14;
		const double Depth = Size.Y * 0.24 / Bands;
		for (int32 i = 0; i < Bands; ++i)
		{
			const FLinearColor Color(0.42f, 0.f, 0.f, Rim * 0.62f * FMath::Square(1.f - float(i) / Bands));
			const double In = i * Depth;
			Box(FVector2D(In, In), FVector2D(Size.X - 2 * In, Depth), Color, LayerId + 1);
			Box(FVector2D(In, Size.Y - In - Depth), FVector2D(Size.X - 2 * In, Depth), Color, LayerId + 1);
			Box(FVector2D(In, In + Depth), FVector2D(Depth, Size.Y - 2 * In - 2 * Depth), Color, LayerId + 1);
			Box(FVector2D(Size.X - In - Depth, In + Depth), FVector2D(Depth, Size.Y - 2 * In - 2 * Depth), Color, LayerId + 1);
		}
	}

	// ---- where the last hits came from: an arc around the crosshair
	for (const FAshfallDamageMarker& Marker : Component->GetMarkers())
	{
		FVector Location;
		FRotator View;
		Controller->GetPlayerViewPoint(Location, View);
		const float Yaw = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(View.Yaw, (-Marker.Direction).Rotation().Yaw));
		TArray<FVector2D> Points;
		for (int32 i = -6; i <= 6; ++i)
		{
			const float Angle = Yaw + i * 0.05f;
			Points.Add(Size * 0.5 + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * 120.0);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, FLinearColor(0.85f, 0.02f, 0.01f, FMath::Clamp(Marker.Life, 0.f, 1.f)), true, 9.f);
	}

	// ---- health bar of the player
	const FVector2D Bar(300.0, 18.0);
	const FVector2D At(48.0, Size.Y - 70.0);
	Box(At - FVector2D(3, 3), Bar + FVector2D(6, 6), FLinearColor(0.f, 0.f, 0.f, 0.65f), LayerId + 3);
	Box(At, FVector2D(Bar.X * Share, Bar.Y), FLinearColor::LerpUsingHSV(FLinearColor(0.75f, 0.03f, 0.02f),
		FLinearColor(0.35f, 0.75f, 0.2f), FMath::Clamp((Share - 0.25f) * 1.6f, 0.f, 1.f)), LayerId + 4);
	Text(FString::Printf(TEXT("HEALTH  %d"), FMath::CeilToInt32(Health->GetHealth())), 12, At - FVector2D(0, 28), 0.f,
		FLinearColor::White);

	// ---- bars over enemies that were hurt a moment ago
	const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(Controller), 0.01f);
	for (TActorIterator<APawn> It(Component->GetWorld()); It; ++It)
	{
		const UAshfallHealthComponent* Other = It->FindComponentByClass<UAshfallHealthComponent>();
		if (!Other || Other == Health || Other->Team == Health->Team || Other->IsDead()
			|| Other->GetTimeSinceDamage() > Component->EnemyBarTime || !Controller->LineOfSightTo(*It))
		{
			continue;
		}
		FVector2D Screen;
		if (!Controller->ProjectWorldLocationToScreen(It->GetActorLocation() + FVector(0.f, 0.f, 112.f), Screen))
		{
			continue;
		}
		const FVector2D Small(90.0, 7.0);
		const FVector2D Corner = Screen / Scale - FVector2D(Small.X * 0.5, 0);
		Box(Corner - FVector2D(2, 2), Small + FVector2D(4, 4), FLinearColor(0.f, 0.f, 0.f, 0.7f), LayerId + 3);
		Box(Corner, FVector2D(Small.X * Other->GetHealthShare(), Small.Y), FLinearColor(0.8f, 0.05f, 0.03f), LayerId + 4);
	}

	if (Health->IsDead())
	{
		Text(TEXT("YOU DIED"), 54, FVector2D(Size.X * 0.5, Size.Y * 0.38), 0.5f, FLinearColor(0.85f, 0.04f, 0.02f));
		Text(TEXT("restarting..."), 16, FVector2D(Size.X * 0.5, Size.Y * 0.38 + 92.0), 0.5f, FLinearColor::White);
	}
	return LayerId + 7;
}
