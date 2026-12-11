#include "Core/AshfallNoise.h"

#include "Combat/AshfallCombatSettings.h"
#include "Core/AshfallLog.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Perception/AISense_Hearing.h"

static TAutoConsoleVariable<int32> CVarDebugNoise(
	TEXT("Ashfall.DebugNoise"), 0,
	TEXT("1 = draw a circle and log a line for every noise event (server / host)."),
	ECVF_Cheat);

const FAshfallNoiseEntry* UAshfallNoiseProfile::Find(const FGameplayTag& Kind) const
{
	for (FGameplayTag Tag = Kind; Tag.IsValid(); Tag = Tag.RequestDirectParent())
	{
		for (const FAshfallNoiseEntry& Entry : Entries)
		{
			if (Entry.Kind == Tag)
			{
				return &Entry;
			}
		}
	}
	return nullptr;
}

namespace AshfallNoise
{
	static FGameplayTag Named(const TCHAR* Name)
	{
		return FGameplayTag::RequestGameplayTag(FName(Name), false);
	}

	FGameplayTag Gunshot() { return Named(TEXT("Noise.Gunshot")); }
	FGameplayTag Reload() { return Named(TEXT("Noise.Reload")); }
	FGameplayTag Melee() { return Named(TEXT("Noise.Melee")); }
	FGameplayTag FootstepSprint() { return Named(TEXT("Noise.Footstep.Sprint")); }
	FGameplayTag ItemDrop() { return Named(TEXT("Noise.Item.Drop")); }

	void Report(const UObject* WorldContext, const FVector& Location, const FGameplayTag& Kind, AActor* Source, float LoudnessScale)
	{
		UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;   // AI and hearing live on the server
		}

		const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
		const UAshfallNoiseProfile* Profile = Settings->NoiseProfile.LoadSynchronous();
		const FAshfallNoiseEntry* Entry = Profile ? Profile->Find(Kind) : nullptr;
		float Range = Settings->FallbackNoiseRangeCm;
		float Loudness = 1.f;
		if (Entry)
		{
			Range = Entry->RangeCm;
			Loudness = Entry->Loudness;
		}
		else
		{
			UE_LOG(LogAshfall, Warning, TEXT("No noise profile entry for '%s'%s: using the fallback range of %.0f cm."), *Kind.ToString(),
				Profile ? TEXT("") : TEXT(" (no noise profile assigned in Ashfall Combat settings)"), Range);
		}
		if (Range <= 0.f)
		{
			return;
		}

		UAISense_Hearing::ReportNoiseEvent(World, Location, Loudness * LoudnessScale, Source, Range, Kind.GetTagName());

#if ENABLE_DRAW_DEBUG
		if (CVarDebugNoise.GetValueOnGameThread() > 0)
		{
			UE_LOG(LogAshfall, Log, TEXT("Noise %s at %s, range %.0f cm, source %s"), *Kind.ToString(), *Location.ToCompactString(), Range, *GetNameSafe(Source));
			DrawDebugCircle(World, Location + FVector(0.f, 0.f, 10.f), Range, 64, FColor::Orange, false, 2.f, 0, 4.f,
				FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), false);
			DrawDebugSphere(World, Location, 25.f, 8, FColor::Red, false, 2.f);
		}
#endif
	}
}
