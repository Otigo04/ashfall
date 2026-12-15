#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshfallNoise.generated.h"

/** How far one kind of noise carries and how loud it is. */
USTRUCT(BlueprintType)
struct FAshfallNoiseEntry
{
	GENERATED_BODY()

	/** Noise.* tag. A tag also covers its children that have no entry of their own (Noise.Gunshot covers Noise.Gunshot.Smg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (Categories = "Noise")) FGameplayTag Kind;
	/** Radius in which listeners can hear it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "0")) float RangeCm = 1000.f;
	/** Strength handed to the hearing sense; listeners may ignore what is too quiet for them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (ClampMin = "0")) float Loudness = 1.f;
};

/** Table of noise kinds (DA_NoiseProfile). Assigned in Project Settings > Game > Ashfall Combat. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallNoiseProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Noise", meta = (TitleProperty = "Kind"))
	TArray<FAshfallNoiseEntry> Entries;

	/** The entry for Kind, or else the one of its closest parent tag. Null if none. */
	const FAshfallNoiseEntry* Find(const FGameplayTag& Kind) const;
};

namespace AshfallNoise
{
	/** The Noise.* tags the game code reports. */
	ASHFALL_API FGameplayTag Gunshot();
	ASHFALL_API FGameplayTag Reload();
	ASHFALL_API FGameplayTag Melee();
	ASHFALL_API FGameplayTag FootstepSprint();
	ASHFALL_API FGameplayTag ItemDrop();
	ASHFALL_API FGameplayTag Hammer();
	ASHFALL_API FGameplayTag Door();

	/**
	 * Server only (does nothing on a client): something made a noise at Location. Looks Kind up in the noise profile
	 * and tells every AI listener in range. LoudnessScale multiplies the profile's loudness.
	 * With "Ashfall.DebugNoise 1" the radius is drawn as a circle.
	 */
	ASHFALL_API void Report(const UObject* WorldContext, const FVector& Location, const FGameplayTag& Kind, AActor* Source, float LoudnessScale = 1.f);
}
