#include "Building/AshfallBuildSupplies.h"
#include "Building/AshfallBuildPieceDefinition.h"

#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace AshfallBuildSupplies
{
	static const UAshfallInventoryComponent* BagOf(const AActor* Builder)
	{
		return Builder ? Builder->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
	}

	int32 CountCarried(const AActor* Builder, const UAshfallItemDefinition* Item)
	{
		const UAshfallInventoryComponent* Bag = BagOf(Builder);
		int32 Count = 0;
		for (int32 Index = 0; Bag && Index < Bag->GetItems().Num(); ++Index)
		{
			const FAshfallItemStack& Stack = Bag->GetItems()[Index];
			Count += Stack.Item == Item ? Stack.Count : 0;
		}
		return Count;
	}

	bool CarriesTool(const AActor* Builder, const FGameplayTag& Tool)
	{
		if (!Tool.IsValid())
		{
			return true;
		}
		const UAshfallInventoryComponent* Bag = BagOf(Builder);
		return Bag && (Bag->HasEquippedTag(Tool) || Bag->GetItems().ContainsByPredicate([&Tool](const FAshfallItemStack& Stack)
		{
			return Stack.IsValid() && Stack.Item->ItemTags.HasTag(Tool);
		}));
	}

	const FAshfallBuildCost* FindMissing(const AActor* Builder, const TArray<FAshfallBuildCost>& Cost)
	{
		return Cost.FindByPredicate([Builder](const FAshfallBuildCost& Entry)
		{
			return Entry.Item && CountCarried(Builder, Entry.Item) < Entry.Count;
		});
	}

	void Take(AActor* Builder, const TArray<FAshfallBuildCost>& Cost)
	{
		UAshfallInventoryComponent* Bag = Builder ? Builder->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
		if (!Bag)
		{
			return;
		}
		for (const FAshfallBuildCost& Entry : Cost)
		{
			int32 Owed = Entry.Count;
			// Consume removes empty stacks, so walk backwards
			for (int32 Index = Bag->GetItems().Num() - 1; Index >= 0 && Owed > 0; --Index)
			{
				const FAshfallItemStack& Stack = Bag->GetItems()[Index];
				if (Stack.Item == Entry.Item)
				{
					const int32 Take = FMath::Min(Owed, Stack.Count);
					if (Bag->Consume(Stack.Id, Take))
					{
						Owed -= Take;
					}
				}
			}
		}
	}

	void Refund(AActor* Builder, const TArray<FAshfallBuildCost>& Cost, float Fraction)
	{
		UAshfallInventoryComponent* Bag = Builder ? Builder->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
		UWorld* World = Builder ? Builder->GetWorld() : nullptr;
		if (!Bag || !World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		for (const FAshfallBuildCost& Entry : Cost)
		{
			FAshfallItemStack Back;
			Back.Item = Entry.Item;
			Back.Count = FMath::FloorToInt(Entry.Count * FMath::Clamp(Fraction, 0.f, 1.f));
			if (!Back.IsValid())
			{
				continue;
			}
			const int32 Left = Bag->Add(Back);
			if (Left > 0)
			{
				Back.Count = Left;
				const APawn* Body = Cast<APawn>(Builder);
				const float FeetOffset = Body ? Body->GetSimpleCollisionHalfHeight() : 0.f;
				AAshfallItemPickup::SpawnAt(World, Back, Builder->GetActorLocation() - FVector(0.f, 0.f, FeetOffset), Builder->GetActorRotation().Yaw);
			}
		}
	}
}
