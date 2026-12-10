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
		MakeTier(0.40f, NSLOCTEXT("Ashfall", "HungerMild", "Hungrig"), Mild),
		MakeTier(0.65f, NSLOCTEXT("Ashfall", "HungerBad", "Sehr hungrig"), Bad),
		MakeTier(0.85f, NSLOCTEXT("Ashfall", "HungerWorst", "Ausgehungert"), Worst) };
	ThirstTiers = {
		MakeTier(0.40f, NSLOCTEXT("Ashfall", "ThirstMild", "Durstig"), Mild),
		MakeTier(0.65f, NSLOCTEXT("Ashfall", "ThirstBad", "Sehr durstig"), Bad),
		MakeTier(0.85f, NSLOCTEXT("Ashfall", "ThirstWorst", "Ausgetrocknet"), Worst) };
	StaminaTiers = {
		MakeTier(0.70f, NSLOCTEXT("Ashfall", "StaminaMild", "Außer Atem"), Mild),
		MakeTier(0.90f, NSLOCTEXT("Ashfall", "StaminaBad", "Erschöpft"), Bad) };
	HealthTiers = {
		MakeTier(0.25f, NSLOCTEXT("Ashfall", "HealthMild", "Leicht verletzt"), Mild),
		MakeTier(0.50f, NSLOCTEXT("Ashfall", "HealthBad", "Verletzt"), Bad),
		MakeTier(0.75f, NSLOCTEXT("Ashfall", "HealthWorst", "Schwer verletzt"), Worst) };
}

const FAshfallMoodleTier* UAshfallVitalsSettings::FindTier(EAshfallItemStat Stat, float Severity) const
{
	const TArray<FAshfallMoodleTier>* Tiers = nullptr;
	switch (Stat)
	{
	case EAshfallItemStat::Health: Tiers = &HealthTiers; break;
	case EAshfallItemStat::Hunger: Tiers = &HungerTiers; break;
	case EAshfallItemStat::Thirst: Tiers = &ThirstTiers; break;
	case EAshfallItemStat::Stamina: Tiers = &StaminaTiers; break;
	}
	const FAshfallMoodleTier* Best = nullptr;
	if (Tiers)
	{
		for (const FAshfallMoodleTier& Tier : *Tiers)
		{
			if (Severity >= Tier.Severity && (!Best || Tier.Severity > Best->Severity))
			{
				Best = &Tier;
			}
		}
	}
	return Best;
}
