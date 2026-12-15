#include "Core/AshfallGameState.h"

#include "Core/AshfallLog.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AAshfallGameState::AAshfallGameState()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAshfallGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallGameState, TimeOfDayHours);
	DOREPLIFETIME(AAshfallGameState, WeatherState);
	DOREPLIFETIME(AAshfallGameState, SharedQuestStage);
	DOREPLIFETIME(AAshfallGameState, SurvivalRateMultiplier);
	DOREPLIFETIME(AAshfallGameState, bGameOver);
}

void AAshfallGameState::SetGameOver(bool bNewGameOver)
{
	if (HasAuthority() && bGameOver != bNewGameOver)
	{
		bGameOver = bNewGameOver;
		ForceNetUpdate();
	}
}

void AAshfallGameState::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}

	TimeOfDayHours = FMath::Fmod(StartTimeOfDayHours, 24.f);
	if (!DefaultWeatherState.IsValid())
	{
		DefaultWeatherState = FGameplayTag::RequestGameplayTag(FName(TEXT("Weather.Overcast")), false);
	}
	WeatherState = DefaultWeatherState;
	OnTimeOfDayChanged.Broadcast(TimeOfDayHours);
	OnWeatherChanged.Broadcast(WeatherState);

	GetWorldTimerManager().SetTimer(TimeOfDayTimer, this, &AAshfallGameState::AdvanceTimeOfDay,
		FMath::Max(TimeOfDayUpdateIntervalSeconds, 0.1f), true);
}

void AAshfallGameState::AdvanceTimeOfDay()
{
	const float HoursPerSecond = TimeOfDayHoursPerRealMinute / 60.f;
	TimeOfDayHours = FMath::Fmod(TimeOfDayHours + HoursPerSecond * TimeOfDayUpdateIntervalSeconds, 24.f);
	OnTimeOfDayChanged.Broadcast(TimeOfDayHours);   // host sees it directly, clients through OnRep_TimeOfDay
}

void AAshfallGameState::SetTimeOfDayHours(float Hours)
{
	if (HasAuthority())
	{
		TimeOfDayHours = FMath::Fmod(FMath::Max(Hours, 0.f), 24.f);
		OnTimeOfDayChanged.Broadcast(TimeOfDayHours);
	}
}

void AAshfallGameState::SetWeatherState(FGameplayTag NewWeather)
{
	if (!HasAuthority() || NewWeather == WeatherState)
	{
		return;
	}
	WeatherState = NewWeather;
	OnWeatherChanged.Broadcast(WeatherState);
}

void AAshfallGameState::SetSharedQuestStage(int32 NewStage)
{
	if (!HasAuthority() || NewStage == SharedQuestStage)
	{
		return;
	}
	SharedQuestStage = NewStage;
	OnQuestStageChanged.Broadcast(SharedQuestStage);
}

void AAshfallGameState::OnRep_TimeOfDay()
{
	OnTimeOfDayChanged.Broadcast(TimeOfDayHours);
}

void AAshfallGameState::OnRep_WeatherState()
{
	OnWeatherChanged.Broadcast(WeatherState);
}

void AAshfallGameState::OnRep_SharedQuestStage()
{
	OnQuestStageChanged.Broadcast(SharedQuestStage);
}
