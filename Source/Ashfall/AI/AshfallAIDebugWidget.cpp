#include "AI/AshfallAIDebugWidget.h"
#include "Combat/AshfallHealthComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

FLinearColor UAshfallAIDebugWidget::ColorFor(EAshfallAwareness Awareness)
{
	switch (Awareness)
	{
	case EAshfallAwareness::Unaware: return FLinearColor(0.12f, 0.5f, 0.16f);
	case EAshfallAwareness::Noticing: return FLinearColor(0.85f, 0.65f, 0.02f);
	case EAshfallAwareness::HeardNoise: return FLinearColor(0.85f, 0.65f, 0.02f);
	case EAshfallAwareness::Searching: return FLinearColor(0.85f, 0.25f, 0.01f);
	case EAshfallAwareness::Combat: return FLinearColor(0.75f, 0.015f, 0.01f);
	default: return FLinearColor(0.08f, 0.08f, 0.08f);
	}
}

const TCHAR* UAshfallAIDebugWidget::SymbolFor(EAshfallAwareness Awareness)
{
	switch (Awareness)
	{
	case EAshfallAwareness::Unaware: return TEXT("•");
	case EAshfallAwareness::Noticing: return TEXT("!?");
	case EAshfallAwareness::HeardNoise: return TEXT("?");
	case EAshfallAwareness::Searching: return TEXT("??");
	case EAshfallAwareness::Combat: return TEXT("!");
	default: return TEXT("X");
	}
}

int32 UAshfallAIDebugWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
		bParentEnabled);

	APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return LayerId;
	}
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(Controller), 0.01f);
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);

	static const FSlateRoundedBoxBrush Round(FLinearColor::White, 10.f);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	auto Box = [&](const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), &Round, ESlateDrawEffect::None, Color);
	};
	/** Centred on Position horizontally. */
	auto Text = [&](const FString& String, int32 FontSize, const FVector2D& Position, const FLinearColor& Color, int32 Layer)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
		const FVector2D Extent = Measure->Measure(String, Font);
		const FVector2D At(Position.X - Extent.X * 0.5, Position.Y);
		FSlateDrawElement::MakeText(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2D(1, 1))), String, Font,
			ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.85f * Color.A));
		FSlateDrawElement::MakeText(OutDrawElements, Layer + 1,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)), String, Font, ESlateDrawEffect::None, Color);
	};
	/** Screen position of a world point; false if it is not in front of the camera. */
	auto Project = [&](const FVector& Point, FVector2D& Out)
	{
		if (!Controller->ProjectWorldLocationToScreen(Point, Out, true))
		{
			return false;
		}
		Out /= Scale;
		return true;
	};

	struct FEntry
	{
		const APawn* Pawn;
		FAshfallAIDebugInfo Info;
		FVector2D Screen;
		float Health, MaxHealth;
		bool bOffScreen;
	};
	TArray<FEntry> Entries;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		AController* Brain = It->GetController();
		if (!Brain || !Brain->Implements<UAshfallAIDebugInterface>())
		{
			continue;
		}
		FEntry Entry;
		Entry.Pawn = *It;
		Entry.Info = IAshfallAIDebugInterface::Execute_GetAIDebugInfo(Brain);
		const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
		Entry.Health = Health ? Health->GetHealth() : 0.f;
		Entry.MaxHealth = Health ? Health->MaxHealth : 1.f;

		FVector Head = It->GetActorLocation() + FVector(0.f, 0.f, 120.f);
		const ACharacter* Character = Cast<ACharacter>(*It);
		if (Character && Character->GetMesh()->DoesSocketExist(TEXT("head")))
		{
			Head = Character->GetMesh()->GetSocketLocation(TEXT("head")) + FVector(0.f, 0.f, 40.f);
		}
		Entry.bOffScreen = !Project(Head, Entry.Screen) || Entry.Screen.X < 40 || Entry.Screen.X > Size.X - 40
			|| Entry.Screen.Y < 40 || Entry.Screen.Y > Size.Y - 90;
		if (Entry.bOffScreen)
		{
			// pin it to the screen edge in its direction
			const FVector Local = View.UnrotateVector(Head - Eye);
			FVector2D Direction(Local.Y, -Local.Z);
			if (Local.X < 0.f && FMath::Abs(Direction.X) < 1.f)
			{
				Direction = FVector2D(0, 1);
			}
			Direction.Normalize();
			const FVector2D Half = Size * 0.5 - FVector2D(90, 110);
			const double Reach = FMath::Min(Half.X / FMath::Max(FMath::Abs(Direction.X), 0.001),
				Half.Y / FMath::Max(FMath::Abs(Direction.Y), 0.001));
			Entry.Screen = Size * 0.5 + Direction * Reach;
		}
		else
		{
			// badge and text stand on the anchor, so they never cover the character
			Entry.Screen.Y = FMath::Max(Entry.Screen.Y - (Entry.Info.Awareness == EAshfallAwareness::Dead ? 10.0 : 44.0), 14.0);
		}
		Entries.Add(Entry);
	}

	const FLinearColor Radio(0.05f, 0.65f, 0.9f);
	for (const FEntry& Entry : Entries)
	{
		const FAshfallAIDebugInfo& Info = Entry.Info;
		const FVector2D At = Entry.Screen;
		const bool bDead = Info.Awareness == EAshfallAwareness::Dead;

		// ---- warnings to allies
		bool bTelling = false;
		if (Info.ToldAge < 1.8f && !bDead)
		{
			for (const AActor* Ally : Info.Told)
			{
				const FEntry* Other = Entries.FindByPredicate([Ally](const FEntry& E) { return E.Pawn == Ally; });
				if (!Other)
				{
					continue;
				}
				bTelling = true;
				const float Fade = FMath::Clamp(1.8f - Info.ToldAge, 0.f, 1.f);
				TArray<FVector2D> Line = { At, Other->Screen };
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Line,
					ESlateDrawEffect::None, Radio.CopyWithNewOpacity(Fade), true, 1.5f);
				// a dot travelling from the sender to the receiver
				const FVector2D Dot = FMath::Lerp(At, Other->Screen, FMath::Frac(Info.ToldAge * 1.4f));
				Box(Dot - FVector2D(4, 4), FVector2D(8, 8), Radio.CopyWithNewOpacity(Fade), LayerId + 2);
				Text(TEXT("ALERT"), 10, (At + Other->Screen) * 0.5 - FVector2D(0, 14), Radio.CopyWithNewOpacity(Fade), LayerId + 3);
			}
		}

		// ---- badge
		const float Side = bDead ? 16.f : 24.f;
		const float Pulse = Info.bSeesTarget ? 1.f + 0.12f * FMath::Sin(World->GetTimeSeconds() * 10.f) : 1.f;
		const FVector2D Badge(Side * Pulse, Side * Pulse);
		if (bTelling)
		{
			Box(At - Badge * 0.5 - FVector2D(3, 3), Badge + FVector2D(6, 6), Radio, LayerId + 4);
		}
		Box(At - Badge * 0.5 - FVector2D(1, 1), Badge + FVector2D(2, 2), FLinearColor(0.f, 0.f, 0.f, 0.8f), LayerId + 5);
		Box(At - Badge * 0.5, Badge, ColorFor(Info.Awareness), LayerId + 6);
		Text(SymbolFor(Info.Awareness), bDead ? 8 : 13, At - FVector2D(0, bDead ? 7 : 11), FLinearColor::White, LayerId + 7);
		if (Info.Awareness == EAshfallAwareness::Noticing)
		{
			Box(At + FVector2D(-12, -Side * 0.5 - 6), FVector2D(24 * FMath::Clamp(Info.Notice, 0.f, 1.f), 3),
				FLinearColor::Yellow, LayerId + 7);
		}
		if (bDead)
		{
			continue;
		}
		const double Below = At.Y + Side * 0.5 + 1;
		Text(Info.Action, 10, FVector2D(At.X, Below), FLinearColor::White, LayerId + 7);
		Text(FString::Printf(TEXT("%s  HP %d/%d  %s %d%s"), *Info.Name, FMath::CeilToInt32(Entry.Health),
			FMath::RoundToInt32(Entry.MaxHealth), *Info.Weapon, Info.Ammo, Info.bSeesTarget ? TEXT("  SEES YOU") : TEXT("")), 8,
			FVector2D(At.X, Below + 16), Info.bSeesTarget ? FLinearColor(1.f, 0.45f, 0.4f) : FLinearColor(0.75f, 0.75f, 0.75f),
			LayerId + 7);
		if (Entry.bOffScreen)
		{
			Text(FString::Printf(TEXT("%d m"), FMath::RoundToInt32(FVector::Dist(Eye, Entry.Pawn->GetActorLocation()) / 100.f)),
				8, FVector2D(At.X, Below + 29), FLinearColor(0.75f, 0.75f, 0.75f), LayerId + 7);
		}

		// ---- markers in the world
		FVector2D Marker;
		if (Info.NoiseAge < 3.f && Project(Info.Noise, Marker))
		{
			Text(TEXT("NOISE"), 16, Marker - FVector2D(0, 28), FLinearColor(1.f, 0.85f, 0.1f), LayerId + 3);
		}
		if (Info.bHasLastKnown && !Info.bSeesTarget && Info.Awareness != EAshfallAwareness::Unaware
			&& Project(Info.LastKnown, Marker))
		{
			Text(Info.Awareness == EAshfallAwareness::HeardNoise ? TEXT("GOING HERE") : TEXT("LAST SEEN"), 15, Marker,
				FLinearColor(1.f, 0.35f, 0.3f), LayerId + 3);
		}
		if (Info.bHasCover && Project(Info.Cover + FVector(0.f, 0.f, 100.f), Marker))
		{
			Text(Info.GoalLabel, 14, Marker, FLinearColor(0.35f, 0.65f, 1.f), LayerId + 3);
		}
	}

	// ---- legend
	const FVector2D Corner(26, 26);
	Box(Corner - FVector2D(12, 12), FVector2D(330, 260), FLinearColor(0.f, 0.f, 0.f, 0.65f), LayerId + 8);
	Text(TEXT("AI DEBUG  (N)"), 17, Corner + FVector2D(152, 0), FLinearColor::White, LayerId + 9);
	const TPair<EAshfallAwareness, const TCHAR*> Rows[] = {
		{ EAshfallAwareness::Unaware, TEXT("unaware") }, { EAshfallAwareness::HeardNoise, TEXT("heard a noise") },
		{ EAshfallAwareness::Noticing, TEXT("is spotting you") }, { EAshfallAwareness::Searching, TEXT("searching you") },
		{ EAshfallAwareness::Combat, TEXT("aggro") } };
	double Y = 34;
	auto Row = [&](const FLinearColor& Color, const TCHAR* Symbol, const TCHAR* Label)
	{
		Box(Corner + FVector2D(0, Y), FVector2D(30, 30), Color, LayerId + 9);
		Text(Symbol, 15, Corner + FVector2D(15, Y + 3), FLinearColor::White, LayerId + 10);
		const double Width = Measure->Measure(FString(Label), FCoreStyle::GetDefaultFontStyle("Bold", 14)).X;
		Text(Label, 14, Corner + FVector2D(44 + Width * 0.5, Y + 4), FLinearColor::White, LayerId + 10);
		Y += 34;
	};
	for (const auto& Entry : Rows)
	{
		Row(ColorFor(Entry.Key), SymbolFor(Entry.Key), Entry.Value);
	}
	Row(Radio, TEXT("»"), TEXT("telling an ally"));
	return LayerId + 12;
}
