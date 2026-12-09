#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AshfallVitalsComponent.generated.h"

class UAshfallBarkWidget;
class UAshfallVitalsWidget;

struct FAshfallDamageMarker
{
	FVector Direction = FVector::ForwardVector;
	float Life = 1.f;
};

/**
 * Player side of health: creates the HUD, remembers where hits came from, shakes off the flash and restarts
 * the level after death. Needs a UAshfallHealthComponent on the same actor.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallVitalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Show what nearby enemies say. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals") bool bShowSubtitles = true;
	UAshfallVitalsComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	/** Seconds until the level restarts after death; 0 = never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals") float RestartDelay = 5.f;
	/** How long an enemy's health bar stays after a hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals") float EnemyBarTime = 5.f;

	const UAshfallHealthComponent* GetHealthComponent() const { return Health; }
	float GetDamageFlash() const { return Flash; }
	const TArray<FAshfallDamageMarker>& GetMarkers() const { return Markers; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION() void HandleDamaged(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
	void Restart();

	UPROPERTY(Transient) TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(Transient) TObjectPtr<UAshfallVitalsWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<UAshfallBarkWidget> Subtitles;
	TArray<FAshfallDamageMarker> Markers;
	float Flash = 0.f;
	FTimerHandle RestartTimer;
};
