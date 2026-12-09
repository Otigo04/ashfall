#include "UI/AshfallVitalsComponent.h"
#include "UI/AshfallVitalsWidget.h"
#include "UI/AshfallBarkWidget.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

UAshfallVitalsComponent::UAshfallVitalsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshfallVitalsComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>();
	if (Health)
	{
		Health->OnDamaged.AddUniqueDynamic(this, &UAshfallVitalsComponent::HandleDamaged);
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallVitalsComponent::HandleDeath);
	}
}

void UAshfallVitalsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
	}
	if (Subtitles)
	{
		Subtitles->RemoveFromParent();
	}
	Super::EndPlay(Reason);
}

void UAshfallVitalsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	Flash = FMath::Max(0.f, Flash - DeltaTime * 1.8f);
	for (int32 i = Markers.Num() - 1; i >= 0; --i)
	{
		Markers[i].Life -= DeltaTime * 0.7f;
		if (Markers[i].Life <= 0.f)
		{
			Markers.RemoveAt(i);
		}
	}
	if (!Widget)
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		if (Controller && Controller->IsLocalController())
		{
			Widget = CreateWidget<UAshfallVitalsWidget>(Controller, UAshfallVitalsWidget::StaticClass());
			if (Widget)
			{
				Widget->Vitals = this;
				Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
				Widget->AddToViewport(15);
			}
			Subtitles = bShowSubtitles ? CreateWidget<UAshfallBarkWidget>(Controller, UAshfallBarkWidget::StaticClass()) : nullptr;
			if (Subtitles)
			{
				Subtitles->SetVisibility(ESlateVisibility::HitTestInvisible);
				Subtitles->AddToViewport(14);
			}
		}
	}
}

void UAshfallVitalsComponent::HandleDamaged(const FAshfallDamageInfo& Info)
{
	Flash = FMath::Min(1.f, Flash + 0.35f + Info.Amount / 60.f);
	if (Info.bPoint)
	{
		Markers.Add({ Info.Direction, 1.2f });
		if (Markers.Num() > 4)
		{
			Markers.RemoveAt(0);
		}
	}
}

void UAshfallVitalsComponent::HandleDeath(const FAshfallDamageInfo&)
{
	if (RestartDelay > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(RestartTimer, this, &UAshfallVitalsComponent::Restart, RestartDelay, false);
	}
}

void UAshfallVitalsComponent::Restart()
{
	// single player test setup; a multiplayer game would respawn through the game mode instead
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}
