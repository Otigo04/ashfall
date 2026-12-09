#pragma once

#include "CoreMinimal.h"
#include "Audio/AshfallAudioSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshfallAudioSubsystem.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/**
 * The one way gameplay code plays a sound: always at a place in the world, spatialised, with the volume and
 * reach of its category. Local only; each machine plays what it simulates.
 */
UCLASS()
class ASHFALL_API UAshfallAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PlayAt(USoundBase* Sound, FVector Location, EAshfallSoundCategory Category, float VolumeScale = 1.f, float Pitch = 1.f);

	/** Convenience for code: does nothing without a world or a sound. */
	static void Play(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, EAshfallSoundCategory Category,
		float VolumeScale = 1.f, float Pitch = 1.f);

private:
	USoundAttenuation* AttenuationFor(EAshfallSoundCategory Category);
	USoundConcurrency* ConcurrencyFor(EAshfallSoundCategory Category);

	UPROPERTY(Transient) TMap<EAshfallSoundCategory, TObjectPtr<USoundAttenuation>> Attenuations;
	UPROPERTY(Transient) TMap<EAshfallSoundCategory, TObjectPtr<USoundConcurrency>> Concurrencies;
};
