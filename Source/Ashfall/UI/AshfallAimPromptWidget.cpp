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
	const AAshfallCharacter* Body = Controller ? Cast<AAshfallCharacter>(Controller->GetPawn()) : nullptr;
	AActor* Focus = Body ? Body->GetFocusedInteractable() : nullptr;
	if (!Controller || Controller->IsInventoryOpen() || !IsValid(Focus) || !Focus->Implements<UAshfallInteractable>())
	{
		return LayerId;
	}
	const FText Prompt = IAshfallInteractable::Execute_GetInteractionPrompt(Focus);
	if (Prompt.IsEmpty())
	{
		return LayerId;
	}

	static constexpr double BelowCenter = 70.0;   // px under the screen center
	static constexpr double PadX = 14.0;
	static constexpr double Height = 30.0;
	static constexpr double KeyBoxWidth = 26.0;
	static constexpr double Gap = 10.0;

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	const FString Text = Prompt.ToString();
	const FVector2D TextSize = Measure->Measure(Text, Font);
	const FVector2D KeySize = Measure->Measure(TEXT("E"), Font);

	const FVector2D Size = AllottedGeometry.GetLocalSize();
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
