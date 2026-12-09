#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallAudioSettings.generated.h"

UENUM(BlueprintType)
enum class EAshfallSoundCategory : uint8
{
	Gunshot,
	WeaponHandling,   // magazine, slide, draw, empty click
	Impact,           // bullet hits the level
	Casing,
	Flesh,
	Footstep,
	Feedback,         // hit confirmation: has a direction but never fades with distance
	Voice             // remarks of characters
};

/** Loudness and reach of one kind of sound. */
USTRUCT(BlueprintType)
struct FAshfallSoundCategorySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0", ClampMax = "2")) float Volume = 0.5f;
	/** Full volume up to this distance from the listener (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0")) float InnerRadius = 300.f;
	/** Fades to silence over this distance after the inner radius (cm). 0 = never fades. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0")) float Falloff = 2500.f;

	/** Sounds of this kind playing at the same time; the oldest one stops. 0 = no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0")) int32 MaxVoices = 0;

	FAshfallSoundCategorySettings() = default;
	FAshfallSoundCategorySettings(float InVolume, float InInner, float InFalloff, int32 InMaxVoices = 0)
		: Volume(InVolume), InnerRadius(InInner), Falloff(InFalloff), MaxVoices(InMaxVoices) {}
};

/** Project Settings > Game > Forgotten Island Audio. Stored in DefaultGame.ini. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Forgotten Island Audio"))
class ASHFALL_API UAshfallAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix", meta = (ClampMin = "0", ClampMax = "2"))
	float MasterVolume = 0.6f;
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Gunshot = FAshfallSoundCategorySettings(0.4f, 400.f, 6000.f);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings WeaponHandling = FAshfallSoundCategorySettings(0.45f, 400.f, 1800.f);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Impact = FAshfallSoundCategorySettings(0.35f, 250.f, 3000.f);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Casing = FAshfallSoundCategorySettings(0.16f, 200.f, 900.f, 4);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Flesh = FAshfallSoundCategorySettings(0.5f, 400.f, 2600.f);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Footstep = FAshfallSoundCategorySettings(0.32f, 300.f, 1800.f, 8);
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Feedback = FAshfallSoundCategorySettings(0.3f, 500.f, 0.f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Mix")
	FAshfallSoundCategorySettings Voice = FAshfallSoundCategorySettings(0.6f, 400.f, 2600.f, 3);

	const FAshfallSoundCategorySettings& Get(EAshfallSoundCategory Category) const;
};
