#include "UI/AshfallCombatHudWidget.h"

#include "Combat/AshfallDownedComponent.h"
#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Player/AshfallCharacter.h"
#include "Core/AshfallGameState.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"

#include "Camera/PlayerCameraManager.h"
#include "Fonts/FontMeasure.h"
#include "GameFramework/GameStateBase.h"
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

	constexpr float BarWidth = 260.f;
	constexpr float BarHeight = 10.f;

	/** Life state overlays: downed, being revived, dead, game over. Draws what the replicated state says, nothing else. */
	int32 PaintLifeState(const AAshfallPlayerController& Controller, const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer)
	{
		const FVector2D Size = Geometry.GetLocalSize();
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FSlateFontInfo Huge = FCoreStyle::GetDefaultFontStyle("Bold", 34);
		const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("Bold", 18);
		const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Regular", 13);
		auto Box = [&](const FVector2D& At, const FVector2D& Extent, const FLinearColor& Color, int32 L)
		{
			FSlateDrawElement::MakeBox(Out, L, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)), White, ESlateDrawEffect::None, Color);
		};
		auto CenteredText = [&](const FString& Text, const FSlateFontInfo& Font, const FVector2D& Center, const FLinearColor& Color, int32 L)
		{
			const FVector2D Extent = Measure->Measure(Text, Font);
			FSlateDrawElement::MakeText(Out, L, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Center - Extent * 0.5)), Text, Font, ESlateDrawEffect::None, Color);
		};
		auto Bar = [&](const FVector2D& Center, float Fraction, const FLinearColor& Color, int32 L)
		{
			const FVector2D At = Center - FVector2D(BarWidth * 0.5f, BarHeight * 0.5f);
			Box(At - FVector2D(2.f, 2.f), FVector2D(BarWidth + 4.f, BarHeight + 4.f), FLinearColor(0.f, 0.f, 0.f, 0.7f), L);
			Box(At, FVector2D(BarWidth * FMath::Clamp(Fraction, 0.f, 1.f), BarHeight), Color, L + 1);
		};

		const UWorld* World = Controller.GetWorld();
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		const AAshfallGameState* Shared = Cast<AAshfallGameState>(GameState);
		const AAshfallPlayerState* Mine = Controller.GetPlayerState<AAshfallPlayerState>();
		const float Now = GameState ? GameState->GetServerWorldTimeSeconds() : 0.f;
		const AAshfallCharacter* Body = Cast<AAshfallCharacter>(Controller.GetPawn());
		const UAshfallDownedComponent* OwnDowned = Body ? Body->GetDowned() : nullptr;

		// team mates who are down: a marker with their remaining time above them
		if (GameState)
		{
			for (const APlayerState* PS : GameState->PlayerArray)
			{
				const AAshfallCharacter* Mate = PS ? Cast<AAshfallCharacter>(PS->GetPawn()) : nullptr;
				if (!Mate || Mate == Body || !Mate->IsDowned())
				{
					continue;
				}
				FVector2D Screen;
				if (Controller.ProjectWorldLocationToScreen(Mate->GetActorLocation() + FVector(0.f, 0.f, 90.f), Screen, true))
				{
					const float Scale = Geometry.GetAbsoluteSize().X > 0.f ? Size.X / Geometry.GetAbsoluteSize().X : 1.f;
					const FVector2D At = Screen * Scale;
					const UAshfallDownedComponent* MateDowned = Mate->GetDowned();
					CenteredText(FString::Printf(TEXT("%s - DOWNED %.0f s"), *PS->GetPlayerName(), MateDowned->GetBleedOutRemaining()),
						Small, At, FLinearColor(1.f, 0.35f, 0.3f), Layer + 2);
				}
			}
		}

		// the helper: progress while holding the key on a downed team mate
		const AAshfallCharacter* Aimed = Body ? Cast<AAshfallCharacter>(Body->GetFocusedInteractable()) : nullptr;
		if (const UAshfallDownedComponent* AimedDowned = Aimed ? Aimed->GetDowned() : nullptr; AimedDowned && AimedDowned->IsDowned())
		{
			const float Progress = AimedDowned->GetReviveProgress();
			if (Progress >= 0.f && AimedDowned->GetReviver() == Mine)
			{
				CenteredText(TEXT("Reviving..."), Big, FVector2D(Size.X * 0.5f, Size.Y * 0.58f), FLinearColor::White, Layer + 3);
				Bar(FVector2D(Size.X * 0.5f, Size.Y * 0.62f), Progress, FLinearColor(0.4f, 0.9f, 0.45f), Layer + 3);
			}
		}

		if (Shared && Shared->IsGameOver())
		{
			Box(FVector2D::ZeroVector, Size, FLinearColor(0.f, 0.f, 0.f, 0.7f), Layer + 4);
			CenteredText(TEXT("GAME OVER"), Huge, Size * FVector2D(0.5, 0.42), FLinearColor(0.9f, 0.2f, 0.15f), Layer + 5);
			CenteredText(Controller.HasAuthority() ? TEXT("Press ENTER to restart") : TEXT("Waiting for the host to restart"),
				Big, Size * FVector2D(0.5, 0.52), FLinearColor::White, Layer + 5);
			return Layer + 6;
		}
		if (OwnDowned && OwnDowned->IsDowned())
		{
			Box(FVector2D::ZeroVector, Size, FLinearColor(0.35f, 0.f, 0.f, 0.22f), Layer + 4);
			CenteredText(TEXT("DOWNED"), Huge, Size * FVector2D(0.5, 0.2), FLinearColor(0.95f, 0.25f, 0.2f), Layer + 5);
			CenteredText(FString::Printf(TEXT("Bleeding out in %.0f s"), OwnDowned->GetBleedOutRemaining()), Big, Size * FVector2D(0.5, 0.27), FLinearColor::White, Layer + 5);
			const float Progress = OwnDowned->GetReviveProgress();
			if (Progress >= 0.f)
			{
				CenteredText(TEXT("A team mate is helping you"), Small, Size * FVector2D(0.5, 0.32), FLinearColor(0.6f, 1.f, 0.65f), Layer + 5);
				Bar(Size * FVector2D(0.5, 0.35), Progress, FLinearColor(0.4f, 0.9f, 0.45f), Layer + 5);
			}
		}
		else if (Mine && Mine->GetLifeState() == EAshfallLifeState::Dead)
		{
			Box(FVector2D::ZeroVector, Size, FLinearColor(0.f, 0.f, 0.f, 0.45f), Layer + 4);
			CenteredText(TEXT("YOU DIED"), Huge, Size * FVector2D(0.5, 0.4), FLinearColor(0.9f, 0.2f, 0.15f), Layer + 5);
			if (Mine->GetRespawnEndTime() > 0.f)
			{
				CenteredText(FString::Printf(TEXT("Respawn in %.0f s"), FMath::Max(0.f, Mine->GetRespawnEndTime() - Now)),
					Big, Size * FVector2D(0.5, 0.48), FLinearColor::White, Layer + 5);
			}
			if (const APawn* Watched = Cast<APawn>(Controller.GetViewTarget()); Watched && Watched != Controller.GetPawn() && Watched->GetPlayerState())
			{
				CenteredText(FString::Printf(TEXT("Watching %s"), *Watched->GetPlayerState()->GetPlayerName()),
					Small, Size * FVector2D(0.5, 0.54), FLinearColor(0.85f, 0.85f, 0.85f), Layer + 5);
			}
		}
		return Layer + 6;
	}
}

int32 UAshfallCombatHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const AAshfallPlayerController* LifeController = Cast<AAshfallPlayerController>(GetOwningPlayer());
	if (LifeController)
	{
		PaintLifeState(*LifeController, AllottedGeometry, OutDrawElements, LayerId + 10);
	}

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
