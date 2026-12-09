#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshfallFootstepComponent.generated.h"

class ACharacter;
class USoundBase;

/**
 * Plays a step whenever the feet are furthest apart (a heel strike), at the leading foot. Works with any walk
 * animation of the mannequin skeleton. A running player is also loud enough for the AI to hear.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallFootstepComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	/** One is picked at random. Empty: SW_Step_01.. from /Game/Ashfall/Audio/SFX/Footsteps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps") TArray<TObjectPtr<USoundBase>> Sounds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps") float WalkVolume = 0.65f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps") float RunVolume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps") float CrouchVolume = 0.3f;
	/** Faster than this counts as running (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps") float RunSpeed = 350.f;
	/** How far AI can hear the player's running steps (cm). 0 = silent for the AI. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footsteps|AI") float RunNoiseRange = 900.f;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	float LastSpread = 0.f;
	float LastChange = 0.f;
	float SinceStep = 1.f;
	float Travelled = 0.f;
};
