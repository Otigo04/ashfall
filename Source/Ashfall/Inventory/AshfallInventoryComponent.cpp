#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"

#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Engine/World.h"

FIntPoint FAshfallItemStack::Footprint() const
{
	const FIntPoint Size = Item ? Item->Size : FIntPoint(1, 1);
	return bRotated ? FIntPoint(Size.Y, Size.X) : Size;
}

UAshfallInventoryComponent::UAshfallInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAshfallInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	Slots.SetNum(WeaponSlots);
	for (const FAshfallItemStack& Stack : StartItems)
	{
		Add(Stack);
	}
	if (StartWeapons.Num() && WeaponSlots > 0)
	{
		// next frame: the weapon component has to be ready
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
		{
			for (int32 i = 0; i < FMath::Min(StartWeapons.Num(), Slots.Num()); ++i)
			{
				if (StartWeapons[i] && StartWeapons[i]->Weapon && !Slots[i].IsValid())
				{
					FAshfallItemStack Stack;
					Stack.Item = StartWeapons[i];
					Stack.Loaded = -1;   // keep whatever the weapon component started with
					SetSlot(i, Stack);
				}
			}
		}));
	}
}

UActorComponent* UAshfallInventoryComponent::Holder() const
{
	const TArray<UActorComponent*> Found = GetOwner()->GetComponentsByInterface(UAshfallWeaponHolderInterface::StaticClass());
	return Found.Num() ? Found[0] : nullptr;
}

void UAshfallInventoryComponent::Changed()
{
	OnChanged.Broadcast();
}

const FAshfallItemStack* UAshfallInventoryComponent::Find(int32 Id) const
{
	return Items.FindByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
}

const FAshfallItemStack* UAshfallInventoryComponent::FindAt(const FIntPoint& Cell) const
{
	return Items.FindByPredicate([&Cell](const FAshfallItemStack& Stack)
	{
		const FIntPoint Size = Stack.Footprint();
		return Cell.X >= Stack.Cell.X && Cell.Y >= Stack.Cell.Y && Cell.X < Stack.Cell.X + Size.X && Cell.Y < Stack.Cell.Y + Size.Y;
	});
}

FAshfallItemStack UAshfallInventoryComponent::GetSlot(int32 Index) const
{
	if (!Slots.IsValidIndex(Index) || !Slots[Index].IsValid())
	{
		return FAshfallItemStack();
	}
	FAshfallItemStack Stack = Slots[Index];
	// the magazine is owned by the weapon: shooting and reloading change it
	if (UActorComponent* Weapons = Holder())
	{
		Stack.Loaded = IAshfallWeaponHolderInterface::Execute_GetSlotLoaded(Weapons, Index);
	}
	return Stack;
}

bool UAshfallInventoryComponent::IsFree(const FIntPoint& Cell, const FIntPoint& Footprint, int32 IgnoreId) const
{
	if (Cell.X < 0 || Cell.Y < 0 || Cell.X + Footprint.X > GridSize.X || Cell.Y + Footprint.Y > GridSize.Y)
	{
		return false;
	}
	for (const FAshfallItemStack& Other : Items)
	{
		const FIntPoint Size = Other.Footprint();
		if (Other.Id != IgnoreId && Cell.X < Other.Cell.X + Size.X && Other.Cell.X < Cell.X + Footprint.X
			&& Cell.Y < Other.Cell.Y + Size.Y && Other.Cell.Y < Cell.Y + Footprint.Y)
		{
			return false;
		}
	}
	return true;
}

bool UAshfallInventoryComponent::FindSpace(const UAshfallItemDefinition* Item, FIntPoint& OutCell, bool& bOutRotated,
	bool bPreferRotated) const
{
	if (!Item)
	{
		return false;
	}
	const int32 Turns = Item->Size.X == Item->Size.Y ? 1 : 2;
	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		const bool bRotated = Turns > 1 && (Turn == 1) != bPreferRotated;
		const FIntPoint Size = bRotated ? FIntPoint(Item->Size.Y, Item->Size.X) : Item->Size;
		for (int32 Y = 0; Y + Size.Y <= GridSize.Y; ++Y)
		{
			for (int32 X = 0; X + Size.X <= GridSize.X; ++X)
			{
				if (IsFree(FIntPoint(X, Y), Size))
				{
					OutCell = FIntPoint(X, Y);
					bOutRotated = bRotated;
					return true;
				}
			}
		}
	}
	return false;
}

int32 UAshfallInventoryComponent::Add(const FAshfallItemStack& Stack)
{
	if (!Stack.IsValid())
	{
		return 0;
	}
	int32 Left = Stack.Count;
	bool bChanged = false;
	for (FAshfallItemStack& Other : Items)
	{
		if (Left > 0 && Other.Item == Stack.Item && Other.Count < Stack.Item->MaxStack)
		{
			const int32 Moved = FMath::Min(Left, Stack.Item->MaxStack - Other.Count);
			Other.Count += Moved;
			Left -= Moved;
			bChanged = true;
		}
	}
	while (Left > 0)
	{
		FAshfallItemStack New = Stack;
		New.Count = FMath::Min(Left, Stack.Item->MaxStack);
		if (!FindSpace(Stack.Item, New.Cell, New.bRotated, Stack.bRotated))
		{
			break;
		}
		New.Id = NextId++;
		Items.Add(New);
		Left -= New.Count;
		bChanged = true;
	}
	if (bChanged)
	{
		Changed();
	}
	return Left;
}

bool UAshfallInventoryComponent::Place(const FAshfallItemStack& Stack, const FIntPoint& Cell, bool bRotated)
{
	if (!Stack.IsValid())
	{
		return false;
	}
	FAshfallItemStack New = Stack;
	New.Cell = Cell;
	New.bRotated = bRotated;
	if (!IsFree(Cell, New.Footprint()))
	{
		return false;
	}
	New.Id = NextId++;
	Items.Add(New);
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Move(int32 Id, const FIntPoint& Cell, bool bRotated)
{
	FAshfallItemStack* Stack = Items.FindByPredicate([Id](const FAshfallItemStack& S) { return S.Id == Id; });
	if (!Stack)
	{
		return false;
	}
	// onto the same kind: pour over as much as fits
	const FAshfallItemStack* Under = FindAt(Cell);
	if (Under && Under->Id != Id && Under->Item == Stack->Item && Under->Count < Stack->Item->MaxStack)
	{
		const int32 UnderId = Under->Id;
		const int32 Moved = FMath::Min(Stack->Count, Stack->Item->MaxStack - Under->Count);
		Items.FindByPredicate([UnderId](const FAshfallItemStack& S) { return S.Id == UnderId; })->Count += Moved;
		Consume(Id, Moved);
		return true;
	}
	FAshfallItemStack Turned = *Stack;
	Turned.bRotated = bRotated;
	if (!IsFree(Cell, Turned.Footprint(), Id))
	{
		return false;
	}
	Stack->Cell = Cell;
	Stack->bRotated = bRotated;
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Remove(int32 Id, FAshfallItemStack& Out)
{
	const int32 Index = Items.IndexOfByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Out = Items[Index];
	Items.RemoveAt(Index);
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Consume(int32 Id, int32 Amount)
{
	const int32 Index = Items.IndexOfByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Items[Index].Count -= Amount;
	if (Items[Index].Count <= 0)
	{
		Items.RemoveAt(Index);
	}
	Changed();
	return true;
}

void UAshfallInventoryComponent::SetWorld(int32 Id, AActor* World)
{
	if (FAshfallItemStack* Stack = Items.FindByPredicate([Id](const FAshfallItemStack& S) { return S.Id == Id; }))
	{
		Stack->World = World;
	}
}

void UAshfallInventoryComponent::Clear()
{
	Items.Reset();
	Changed();
}

bool UAshfallInventoryComponent::SetSlot(int32 Index, const FAshfallItemStack& Stack)
{
	if (!Slots.IsValidIndex(Index) || Slots[Index].IsValid() || !Stack.IsValid() || !Stack.Item->IsWeapon())
	{
		return false;
	}
	Slots[Index] = Stack;
	Slots[Index].bRotated = false;
	Slots[Index].World = nullptr;
	if (UActorComponent* Weapons = Holder())
	{
		const int32 Loaded = Stack.Loaded >= 0 ? Stack.Loaded : IAshfallWeaponHolderInterface::Execute_GetSlotLoaded(Weapons, Index);
		Slots[Index].Loaded = Loaded;
		IAshfallWeaponHolderInterface::Execute_SetSlotWeapon(Weapons, Index, Stack.Item->Weapon, Loaded, Stack.Item->Caliber);
	}
	Changed();
	return true;
}

bool UAshfallInventoryComponent::TakeSlot(int32 Index, FAshfallItemStack& Out)
{
	if (!Slots.IsValidIndex(Index) || !Slots[Index].IsValid())
	{
		return false;
	}
	Out = Slots[Index];
	if (UActorComponent* Weapons = Holder())
	{
		Out.Loaded = IAshfallWeaponHolderInterface::Execute_GetSlotLoaded(Weapons, Index);
		IAshfallWeaponHolderInterface::Execute_SetSlotWeapon(Weapons, Index, nullptr, 0, NAME_None);
	}
	Slots[Index] = FAshfallItemStack();
	Changed();
	return true;
}

float UAshfallInventoryComponent::GetWeight() const
{
	float Total = 0.f;
	for (const FAshfallItemStack& Stack : Items)
	{
		Total += Stack.IsValid() ? Stack.Item->Weight * Stack.Count : 0.f;
	}
	for (const FAshfallItemStack& Stack : Slots)
	{
		Total += Stack.IsValid() ? Stack.Item->Weight : 0.f;
	}
	return Total;
}

int32 UAshfallInventoryComponent::CountAmmo_Implementation(FName Caliber) const
{
	int32 Total = 0;
	for (const FAshfallItemStack& Stack : Items)
	{
		if (Stack.IsValid() && Stack.Item->IsAmmo() && Stack.Item->Caliber == Caliber)
		{
			Total += Stack.Count;
		}
	}
	return Total;
}

int32 UAshfallInventoryComponent::TakeAmmo_Implementation(FName Caliber, int32 Amount)
{
	int32 Taken = 0;
	// from the back, so the stacks at the top of the grid stay full longest
	for (int32 i = Items.Num() - 1; i >= 0 && Taken < Amount; --i)
	{
		FAshfallItemStack& Stack = Items[i];
		if (!Stack.IsValid() || !Stack.Item->IsAmmo() || Stack.Item->Caliber != Caliber)
		{
			continue;
		}
		const int32 Moved = FMath::Min(Stack.Count, Amount - Taken);
		Stack.Count -= Moved;
		Taken += Moved;
		if (Stack.Count <= 0)
		{
			Items.RemoveAt(i);
		}
	}
	if (Taken > 0)
	{
		Changed();
	}
	return Taken;
}
