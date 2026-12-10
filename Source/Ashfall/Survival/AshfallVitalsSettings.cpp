#include "Survival/AshfallVitalsSettings.h"

namespace
{
	FAshfallMoodleTier MakeTier(float Severity, const FText& Label, const FLinearColor& Color)
	{
		FAshfallMoodleTier Tier;
		Tier.Severity = Severity;
		Tier.Label = Label;
		Tier.Color = Color;
		return Tier;
	}
}

UAshfallVitalsSettings::UAshfallVitalsSettings()
{
	const FLinearColor Mild(0.86f, 0.78f, 0.36f);
	const FLinearColor Bad(0.92f, 0.55f, 0.2f);
	const FLinearColor Worst(0.86f, 0.2f, 0.16f);

	// Defaults, editable in Project Settings. A severity of 0.4 is "60 % full" for hunger.
	HungerTiers = {
		MakeTier(0.40f, NSLOCTEXT("Ashfall", "HungerMild", "Hungry"), Mild),
		MakeTier(0.65f, NSLOCTEXT("Ashfall", "HungerBad", "Very hungry"), Bad),
		MakeTier(0.85f, NSLOCTEXT("Ashfall", "HungerWorst", "Starving"), Worst) };
	ThirstTiers = {
		MakeTier(0.40f, NSLOCTEXT("Ashfall", "ThirstMild", "Thirsty"), Mild),
		MakeTier(0.65f, NSLOCTEXT("Ashfall", "ThirstBad", "Very thirsty"), Bad),
		MakeTier(0.85f, NSLOCTEXT("Ashfall", "ThirstWorst", "Dehydrated"), Worst) };
	StaminaTiers = {
		MakeTier(0.70f, NSLOCTEXT("Ashfall", "StaminaMild", "Out of breath"), Mild),
		MakeTier(0.90f, NSLOCTEXT("Ashfall", "StaminaBad", "Exhausted"), Bad) };
	BurdenTiers = {
		MakeTier(0.01f, NSLOCTEXT("Ashfall", "BurdenMild", "Heavily loaded"), Mild),
		MakeTier(0.50f, NSLOCTEXT("Ashfall", "BurdenBad", "Overloaded"), Bad),
		MakeTier(1.00f, NSLOCTEXT("Ashfall", "BurdenWorst", "Fully overloaded"), Worst) };
	HealthTiers = {
		MakeTier(0.25f, NSLOCTEXT("Ashfall", "HealthMild", "Lightly injured"), Mild),
		MakeTier(0.50f, NSLOCTEXT("Ashfall", "HealthBad", "Injured"), Bad),
		MakeTier(0.75f, NSLOCTEXT("Ashfall", "HealthWorst", "Badly injured"), Worst) };
}

namespace
{
	const FAshfallMoodleTier* PickTier(const TArray<FAshfallMoodleTier>& Tiers, float Severity)
	{
		const FAshfallMoodleTier* Best = nullptr;
		for (const FAshfallMoodleTier& Tier : Tiers)
		{
			if (Severity >= Tier.Severity && (!Best || Tier.Severity > Best->Severity))
			{
				Best = &Tier;
			}
		}
		return Best;
	}
}

const FAshfallMoodleTier* UAshfallVitalsSettings::FindTier(EAshfallItemStat Stat, float Severity) const
{
	switch (Stat)
	{
	case EAshfallItemStat::Health: return PickTier(HealthTiers, Severity);
	case EAshfallItemStat::Hunger: return PickTier(HungerTiers, Severity);
	case EAshfallItemStat::Thirst: return PickTier(ThirstTiers, Severity);
	case EAshfallItemStat::Stamina: return PickTier(StaminaTiers, Severity);
	}
	return nullptr;
}

const FAshfallMoodleTier* UAshfallVitalsSettings::FindBurdenTier(float Severity) const
{
	return PickTier(BurdenTiers, Severity);
}
