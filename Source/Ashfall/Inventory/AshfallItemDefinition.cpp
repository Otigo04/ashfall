#include "Inventory/AshfallItemDefinition.h"

void UAshfallItemDefinition::PostLoad()
{
	Super::PostLoad();

	// Alpha assets stored healing in HealAmount. Move it into the effect list once.
	if (HealAmount > 0.f)
	{
		if (!HasEffect(EAshfallItemStat::Health))
		{
			FAshfallItemEffect Effect;
			Effect.Stat = EAshfallItemStat::Health;
			Effect.Amount = HealAmount;
			Effects.Add(Effect);
			bConsumable = true;
		}
		HealAmount = 0.f;
	}
}

float UAshfallItemDefinition::GetEffectAmount(EAshfallItemStat Stat) const
{
	float Total = 0.f;
	for (const FAshfallItemEffect& Effect : Effects)
	{
		if (Effect.Stat == Stat)
		{
			Total += Effect.Amount;
		}
	}
	return Total;
}
