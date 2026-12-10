#include "UI/AshfallAimPromptWidget.h"

#include "Player/AshfallCharacter.h"
#include "Player/AshfallInteractable.h"
#include "Player/AshfallPlayerController.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

int32 UAshfallAimPromptWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(GetOwningPlayer());
	if (!Controller)
	{
		return LayerId;
	}
	static constexpr double BelowCenter = 70.0;   // px under the screen center
	static constexpr double PadX = 14.0;
	static constexpr double Height = 30.0;
	static constexpr double KeyBoxWidth = 26.0;
	static constexpr double Gap = 10.0;
	static constexpr double NoticeAbovePrompt = 40.0;   // px between the notice and the prompt line

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	const FVector2D Size = AllottedGeometry.GetLocalSize();

	// short message from the server ("Bag full"): centered, above where the prompt line sits
	const FText Notice = Controller->GetNotice();
	if (!Notice.IsEmpty())
	{
		const FString NoticeText = Notice.ToString();
		const FVector2D NoticeSize = Measure->Measure(NoticeText, Font);
		const double NoticeWidth = PadX + NoticeSize.X + PadX;
		const FVector2D NoticeAt(Size.X * 0.5 - NoticeWidth * 0.5, Size.Y * 0.5 + BelowCenter - NoticeAbovePrompt);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2D(NoticeWidth, Height), FSlateLayoutTransform(NoticeAt)),
			White, ESlateDrawEffect::None, FLinearColor(0.12f, 0.02f, 0.02f, 0.85f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
			AllottedGeometry.ToPaintGeometry(NoticeSize, FSlateLayoutTransform(NoticeAt + FVector2D(PadX, (Height - NoticeSize.Y) * 0.5))),
			NoticeText, Font, ESlateDrawEffect::None, FLinearColor(1.f, 0.55f, 0.45f));
	}

	const AAshfallCharacter* Body = Cast<AAshfallCharacter>(Controller->GetPawn());
	AActor* Focus = Body ? Body->GetFocusedInteractable() : nullptr;
	if (Controller->IsInventoryOpen() || !IsValid(Focus) || !Focus->Implements<UAshfallInteractable>())
	{
		return LayerId + 4;
	}
	const FText Prompt = IAshfallInteractable::Execute_GetInteractionPrompt(Focus);
	if (Prompt.IsEmpty())
	{
		return LayerId + 4;
	}

	const FString Text = Prompt.ToString();
	const FVector2D TextSize = Measure->Measure(Text, Font);
	const FVector2D KeySize = Measure->Measure(TEXT("E"), Font);

	const double Width = PadX + KeyBoxWidth + Gap + TextSize.X + PadX;
	const FVector2D At(Size.X * 0.5 - Width * 0.5, Size.Y * 0.5 + BelowCenter);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2D(Width, Height), FSlateLayoutTransform(At)),
		White, ESlateDrawEffect::None, FLinearColor(0.006f, 0.006f, 0.008f, 0.78f));
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
		AllottedGeometry.ToPaintGeometry(FVector2D(KeyBoxWidth, Height - 8.0), FSlateLayoutTransform(At + FVector2D(PadX, 4.0))),
		White, ESlateDrawEffect::None, FLinearColor(0.85f, 0.75f, 0.35f));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
		AllottedGeometry.ToPaintGeometry(KeySize, FSlateLayoutTransform(At + FVector2D(PadX + (KeyBoxWidth - KeySize.X) * 0.5, (Height - KeySize.Y) * 0.5))),
		TEXT("E"), Font, ESlateDrawEffect::None, FLinearColor(0.02f, 0.02f, 0.02f));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
		AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(At + FVector2D(PadX + KeyBoxWidth + Gap, (Height - TextSize.Y) * 0.5))),
		Text, Font, ESlateDrawEffect::None, FLinearColor::White);
	return LayerId + 4;
}
