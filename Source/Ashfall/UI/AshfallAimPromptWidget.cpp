#include "UI/AshfallAimPromptWidget.h"

#include "Building/AshfallBuildSettings.h"
#include "Building/AshfallBuildingComponent.h"
#include "Inventory/AshfallItemDefinition.h"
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

	// build mode: what is being built, what it costs, why the preview is red
	const UAshfallBuildingComponent* Building = Body ? Body->FindComponentByClass<UAshfallBuildingComponent>() : nullptr;
	if (const UAshfallBuildPieceDefinition* Piece = Building && Building->IsBuilding() ? Building->GetSelected() : nullptr)
	{
		static constexpr double LineHeight = 22.0;
		static constexpr double AboveBottom = 190.0;   // px, clear of the status bars
		TArray<TPair<FString, FLinearColor>> Lines;
		Lines.Emplace(FString::Printf(TEXT("BUILD: %s"), *Piece->DisplayName.ToString()), FLinearColor(0.85f, 0.75f, 0.35f));
		FString Costs;
		for (const FAshfallBuildCost& Cost : Piece->Cost)
		{
			if (Cost.Item)
			{
				Costs += FString::Printf(TEXT("%s%s %d/%d"), Costs.IsEmpty() ? TEXT("") : TEXT("   "),
					*Cost.Item->DisplayName.ToString(), Building->CountCarried(Cost.Item), Cost.Count);
			}
		}
		Lines.Emplace(Costs, FLinearColor::White);
		Lines.Emplace(UAshfallBuildSettings::Get()->Pieces.Num() > 1
			? TEXT("[LMB] Place   [R] Rotate   [Q] Next   [B] Done") : TEXT("[LMB] Place   [R] Rotate   [B] Done"), FLinearColor(0.65f, 0.65f, 0.68f));
		if (Building->GetPreviewCheck() != EAshfallBuildCheck::Ok)
		{
			Lines.Emplace(UAshfallBuildingComponent::Describe(Building->GetPreviewCheck()).ToString(), FLinearColor(1.f, 0.35f, 0.28f));
		}
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			const FVector2D LineSize = Measure->Measure(Lines[Index].Key, Font);
			const FVector2D LineAt(Size.X * 0.5 - LineSize.X * 0.5, Size.Y - AboveBottom + Index * LineHeight);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2D(LineSize.X + PadX * 2.0, LineHeight), FSlateLayoutTransform(LineAt - FVector2D(PadX, 0.0))),
				White, ESlateDrawEffect::None, FLinearColor(0.006f, 0.006f, 0.008f, 0.78f));
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(LineSize, FSlateLayoutTransform(LineAt)),
				Lines[Index].Key, Font, ESlateDrawEffect::None, Lines[Index].Value);
		}
	}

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
