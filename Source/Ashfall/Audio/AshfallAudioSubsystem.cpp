#include "Audio/AshfallAudioSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIAudio, Log, All);

const FAshfallSoundCategorySettings& UAshfallAudioSettings::Get(EAshfallSoundCategory Category) const
{
	switch (Category)
	{
	case EAshfallSoundCategory::Gunshot: return Gunshot;
	case EAshfallSoundCategory::WeaponHandling: return WeaponHandling;
	case EAshfallSoundCategory::Impact: return Impact;
	case EAshfallSoundCategory::Casing: return Casing;
	case EAshfallSoundCategory::Flesh: return Flesh;
	case EAshfallSoundCategory::Footstep: return Footstep;
	case EAshfallSoundCategory::Voice: return Voice;
	default: return Feedback;
	}
}

USoundAttenuation* UAshfallAudioSubsystem::AttenuationFor(EAshfallSoundCategory Category)
{
	if (const TObjectPtr<USoundAttenuation>* Found = Attenuations.Find(Category))
	{
		return *Found;
	}
	const FAshfallSoundCategorySettings& Settings = GetDefault<UAshfallAudioSettings>()->Get(Category);
	USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& A = Attenuation->Attenuation;
	A.bSpatialize = true;
	A.bAttenuate = Settings.Falloff > 0.f;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector(Settings.InnerRadius, 0.f, 0.f);
	A.FalloffDistance = Settings.Falloff;
	// far sounds also get duller, which makes distance audible
	A.bAttenuateWithLPF = A.bAttenuate;
	A.LPFRadiusMin = Settings.InnerRadius;
	A.LPFRadiusMax = Settings.InnerRadius + Settings.Falloff;
	A.LPFFrequencyAtMin = 20000.f;
	A.LPFFrequencyAtMax = 3000.f;
	Attenuations.Add(Category, Attenuation);
	return Attenuation;
}

USoundConcurrency* UAshfallAudioSubsystem::ConcurrencyFor(EAshfallSoundCategory Category)
{
	if (const TObjectPtr<USoundConcurrency>* Found = Concurrencies.Find(Category))
	{
		return *Found;
	}
	const int32 MaxVoices = GetDefault<UAshfallAudioSettings>()->Get(Category).MaxVoices;
	USoundConcurrency* Concurrency = nullptr;
	if (MaxVoices > 0)
	{
		Concurrency = NewObject<USoundConcurrency>(this);
		Concurrency->Concurrency.MaxCount = MaxVoices;
		Concurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
	}
	Concurrencies.Add(Category, Concurrency);
	return Concurrency;
}

void UAshfallAudioSubsystem::PlayAt(USoundBase* Sound, FVector Location, EAshfallSoundCategory Category, float VolumeScale, float Pitch)
{
	if (!Sound)
	{
		return;
	}
	const UAshfallAudioSettings* Settings = GetDefault<UAshfallAudioSettings>();
	const float Volume = Settings->MasterVolume * Settings->Get(Category).Volume * VolumeScale;
	if (Volume > KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogFIAudio, Verbose, TEXT("[AshfallAudio] %s category=%d volume=%.2f at=%s"), *Sound->GetName(),
			static_cast<int32>(Category), Volume, *Location.ToCompactString());
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume, Pitch, 0.f, AttenuationFor(Category),
			ConcurrencyFor(Category));
	}
}

void UAshfallAudioSubsystem::Play(const UObject* WorldContext, USoundBase* Sound, const FVector& Location,
	EAshfallSoundCategory Category, float VolumeScale, float Pitch)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (UAshfallAudioSubsystem* Audio = World ? World->GetSubsystem<UAshfallAudioSubsystem>() : nullptr)
	{
		Audio->PlayAt(Sound, Location, Category, VolumeScale, Pitch);
	}
}
