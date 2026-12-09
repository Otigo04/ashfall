#include "AI/AshfallAIDebugComponent.h"
#include "AI/AshfallAIDebugWidget.h"
#include "AI/AshfallAIDebugInterface.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UAshfallAIDebugComponent::UAshfallAIDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshfallAIDebugComponent::SetDebugEnabled(bool bEnable)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Controller || !Controller->IsLocalController() || bEnabled == bEnable)
	{
		return;
	}
	bEnabled = bEnable;
	if (bEnabled && !Widget)
	{
		Widget = CreateWidget<UAshfallAIDebugWidget>(Controller, UAshfallAIDebugWidget::StaticClass());
		if (Widget)
		{
			Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
			Widget->AddToViewport(30);
		}
	}
	else if (!bEnabled && Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	OnDebugToggled.Broadcast(bEnabled);
}

void UAshfallAIDebugComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	Super::EndPlay(Reason);
}

void UAshfallAIDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}
	if (!bStarted)
	{
		bStarted = true;
		SetDebugEnabled(bStartEnabled);
	}
	if (Controller->WasInputKeyJustPressed(ToggleKey))
	{
		SetDebugEnabled(!bEnabled);
	}
	if (bEnabled && bDrawWorld)
	{
		DrawWorld();
	}
}

void UAshfallAIDebugComponent::DrawWorld() const
{
	UWorld* World = GetWorld();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		AController* Brain = It->GetController();
		if (!Brain || !Brain->Implements<UAshfallAIDebugInterface>())
		{
			continue;
		}
		const FAshfallAIDebugInfo Info = IAshfallAIDebugInterface::Execute_GetAIDebugInfo(Brain);
		if (Info.Awareness == EAshfallAwareness::Dead)
		{
			continue;
		}
		const FColor Color = UAshfallAIDebugWidget::ColorFor(Info.Awareness).ToFColor(true);
		const FVector Floor = It->GetActorLocation() - FVector(0.f, 0.f, It->GetSimpleCollisionHalfHeight() - 8.f);

		// sight cone on the floor
		const float Yaw = It->GetBaseAimRotation().Yaw;
		FVector Last = Floor;
		const int32 Segments = 14;
		for (int32 i = 0; i <= Segments; ++i)
		{
			const float Angle = Yaw - Info.SightHalfAngle + 2.f * Info.SightHalfAngle * i / Segments;
			const FVector Point = Floor + FRotator(0.f, Angle, 0.f).Vector() * Info.SightRange;
			DrawDebugLine(World, Last, Point, Color, false, -1.f, 0, 1.5f);
			Last = Point;
		}
		DrawDebugLine(World, Last, Floor, Color, false, -1.f, 0, 1.5f);

		if (Info.bHasCover)
		{
			DrawDebugBox(World, Info.Cover + FVector(0.f, 0.f, 45.f), FVector(28.f, 28.f, 45.f), FColor(60, 140, 255),
				false, -1.f, SDPG_Foreground, 1.5f);
			DrawDebugLine(World, Floor, Info.Cover, FColor(60, 140, 255), false, -1.f, SDPG_Foreground, 1.5f);
			if (!Info.Peek.Equals(Info.Cover, 20.f))
			{
				DrawDebugLine(World, Info.Cover + FVector(0.f, 0.f, 20.f), Info.Peek + FVector(0.f, 0.f, 20.f),
					FColor(255, 150, 40), false, -1.f, SDPG_Foreground, 2.f);
			}
		}
		if (Info.bHasLastKnown && Info.Awareness != EAshfallAwareness::Unaware)
		{
			DrawDebugLine(World, It->GetActorLocation() + FVector(0.f, 0.f, 60.f), Info.LastKnown + FVector(0.f, 0.f, 30.f),
				Info.bSeesTarget ? FColor::Red : FColor(150, 90, 90), false, -1.f, SDPG_Foreground, Info.bSeesTarget ? 1.5f : 0.f);
		}
	}
}
