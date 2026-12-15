#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayTagContainer.h"
#include "AshfallGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnTimeOfDayChanged, float, Hours);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnWeatherChanged, FGameplayTag, NewWeather);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnQuestStageChanged, int32, NewStage);

/**
 * Replicated to everybody: shared world state. M2 only holds placeholders (time of day, weather tag, quest
 * stage); real day/night and weather logic comes later. Values change on the server only, the delegates tell
 * local systems (UI, lighting) about changes. No logic in widgets.
 */
UCLASS()
class ASHFALL_API AAshfallGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AAshfallGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintPure, Category = "Ashfall|World")
	float GetTimeOfDayHours() const { return TimeOfDayHours; }

	UFUNCTION(BlueprintPure, Category = "Ashfall|World")
	FGameplayTag GetWeatherState() const { return WeatherState; }

	UFUNCTION(BlueprintPure, Category = "Ashfall|World")
	int32 GetSharedQuestStage() const { return SharedQuestStage; }

	/** World rate for hunger, thirst and stamina. 1 = normal. The host will set it from the difficulty preset. */
	UFUNCTION(BlueprintPure, Category = "Ashfall|World")
	float GetSurvivalRateMultiplier() const { return SurvivalRateMultiplier; }

	/** The whole group is down or dead: the run is over until the host restarts. */
	UFUNCTION(BlueprintPure, Category = "Ashfall|World")
	bool IsGameOver() const { return bGameOver; }

	/** Server only. */
	void SetGameOver(bool bNewGameOver);

	/** Server only (loading a save). */
	void SetTimeOfDayHours(float Hours);
	/** Server only. */
	UFUNCTION(BlueprintCallable, Category = "Ashfall|World")
	void SetWeatherState(FGameplayTag NewWeather);

	/** Server only. */
	UFUNCTION(BlueprintCallable, Category = "Ashfall|World")
	void SetSharedQuestStage(int32 NewStage);

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|World")
	FAshfallOnTimeOfDayChanged OnTimeOfDayChanged;

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|World")
	FAshfallOnWeatherChanged OnWeatherChanged;

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|World")
	FAshfallOnQuestStageChanged OnQuestStageChanged;

protected:
	/** In-game hours that pass per real minute (0.5 = a day lasts 48 real minutes). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning", meta = (ClampMin = "0"))
	float TimeOfDayHoursPerRealMinute = 0.5f;

	/** How often the server advances (and so replicates) the clock. A timer, not tick. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning", meta = (ClampMin = "0.1"))
	float TimeOfDayUpdateIntervalSeconds = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning", meta = (ClampMin = "0", ClampMax = "24"))
	float StartTimeOfDayHours = 14.f;

	/** Used when the server starts; empty falls back to Weather.Overcast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning")
	FGameplayTag DefaultWeatherState;

	/** Scales how fast hunger and thirst rise (a world setting; difficulty presets come later). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Ashfall|Tuning", meta = (ClampMin = "0"))
	float SurvivalRateMultiplier = 1.f;

	UPROPERTY(ReplicatedUsing = OnRep_TimeOfDay)
	float TimeOfDayHours = 14.f;

	UPROPERTY(ReplicatedUsing = OnRep_WeatherState)
	FGameplayTag WeatherState;

	UPROPERTY(ReplicatedUsing = OnRep_SharedQuestStage)
	int32 SharedQuestStage = 0;

	UPROPERTY(Replicated)
	bool bGameOver = false;

	UFUNCTION()
	void OnRep_TimeOfDay();

	UFUNCTION()
	void OnRep_WeatherState();

	UFUNCTION()
	void OnRep_SharedQuestStage();

private:
	void AdvanceTimeOfDay();

	FTimerHandle TimeOfDayTimer;
};
