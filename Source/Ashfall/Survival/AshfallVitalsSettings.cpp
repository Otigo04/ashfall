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
	BurdenTiers = {
		MakeTier(0.01f, NSLOCTEXT("Ashfall", "BurdenMild", "Schwer beladen"), Mild),
		MakeTier(0.50f, NSLOCTEXT("Ashfall", "BurdenBad", "\u00dcberladen"), Bad),
		MakeTier(1.00f, NSLOCTEXT("Ashfall", "BurdenWorst", "V\u00f6llig \u00fcberladen"), Worst) };
	HealthTiers = {
		MakeTier(0.25f, NSLOCTEXT("Ashfall", "HealthMild", "Leicht verletzt"), Mild),
		MakeTier(0.50f, NSLOCTEXT("Ashfall", "HealthBad", "Verletzt"), Bad),
		MakeTier(0.75f, NSLOCTEXT("Ashfall", "HealthWorst", "Schwer verletzt"), Worst) };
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
