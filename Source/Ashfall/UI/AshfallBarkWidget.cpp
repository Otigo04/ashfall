#include "UI/AshfallBarkWidget.h"
#include "AI/AshfallBarkComponent.h"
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

int32 UAshfallBarkWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Controller || !World || !Controller->GetPawn())
	{
		return LayerId;
	}
	const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(Controller), 0.01f);
	static const FSlateRoundedBoxBrush Round(FLinearColor::White, 6.f);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FontSize);

	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const UAshfallBarkComponent* Bark = It->FindComponentByClass<UAshfallBarkComponent>();
		if (!Bark || Bark->GetLine().IsEmpty() || Bark->GetLineAge() > ShowSeconds || !UAshfallHealthComponent::IsAliveActor(*It)
			|| FVector::Dist(It->GetActorLocation(), Controller->GetPawn()->GetActorLocation()) > Range)
		{
			continue;
		}
		FVector2D At;
		const FVector Head = It->GetMesh()->GetSocketLocation(TEXT("head")) + FVector(0.f, 0.f, 40.f);
		if (!Controller->ProjectWorldLocationToScreen(Head, At, true))
		{
			continue;
		}
		At /= Scale;
		const float Alpha = FMath::Clamp((ShowSeconds - Bark->GetLineAge()) / 0.4f, 0.f, 1.f);
		const FVector2D Extent = Measure->Measure(Bark->GetLine(), Font);
		// above the place where the AI debug badge sits
		const FVector2D Corner(At.X - Extent.X * 0.5, At.Y - 80.0);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(Extent + FVector2D(14, 6), FSlateLayoutTransform(Corner - FVector2D(7, 3))), &Round,
			ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.6f * Alpha));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Corner)), Bark->GetLine(), Font,
			ESlateDrawEffect::None, FLinearColor(1.f, 0.95f, 0.8f, Alpha));
	}
	return LayerId + 2;
}
