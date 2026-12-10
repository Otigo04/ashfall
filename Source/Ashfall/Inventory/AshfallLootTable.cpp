#include "Inventory/AshfallLootTable.h"
#include "Inventory/AshfallItemDefinition.h"

void UAshfallLootTable::Roll(TArray<FAshfallItemStack>& Out) const
{
	float TotalWeight = 0.f;
	for (const FAshfallLootTableEntry& Entry : Entries)
	{
		TotalWeight += FMath::Max(Entry.Weight, 0.f);
	}
	if (TotalWeight <= 0.f)
	{
		return;
	}
	const int32 Rolls = FMath::RandRange(FMath::Min(MinRolls, MaxRolls), FMath::Max(MinRolls, MaxRolls));
	for (int32 Roll = 0; Roll < Rolls; ++Roll)
	{
		float Pick = FMath::FRandRange(0.f, TotalWeight);
		for (const FAshfallLootTableEntry& Entry : Entries)
		{
			Pick -= FMath::Max(Entry.Weight, 0.f);
			if (Pick > 0.f)
			{
				continue;
			}
			if (Entry.Item)
			{
				FAshfallItemStack Stack;
				Stack.Item = Entry.Item;
				Stack.Count = FMath::RandRange(FMath::Min(Entry.CountMin, Entry.CountMax), FMath::Max(Entry.CountMin, Entry.CountMax));
				Out.Add(Stack);
			}
			break;
		}
	}
}
