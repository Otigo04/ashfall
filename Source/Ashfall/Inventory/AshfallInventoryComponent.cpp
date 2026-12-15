#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallLootContainer.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Player/AshfallPlayerController.h"
#include "Survival/AshfallSurvivalStatsComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#endif

FIntPoint FAshfallItemStack::Footprint() const
{
	const FIntPoint Size = Item ? Item->Size : FIntPoint(1, 1);
	return bRotated ? FIntPoint(Size.Y, Size.X) : Size;
}

UAshfallInventoryComponent::UAshfallInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshfallInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Only the owning player sees what it carries; a container's grid goes to everybody (ContentCondition).
	FDoRepLifetimeParams ContentParams;
	ContentParams.Condition = ContentCondition;
	DOREPLIFETIME_WITH_PARAMS_FAST(UAshfallInventoryComponent, ItemList, ContentParams);
	DOREPLIFETIME_CONDITION(UAshfallInventoryComponent, Slots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallInventoryComponent, Equipment, COND_OwnerOnly);
}

void UAshfallInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!bLocalView && !GetOwner()->HasAuthority())
	{
		return;   // the content arrives by replication
	}
	Slots.SetNum(WeaponSlots);
	Equipment.SetNum(static_cast<int32>(EAshfallEquipSlot::Count));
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

bool UAshfallInventoryComponent::CanChange() const
{
	if (bLocalView || GetOwner()->HasAuthority())
	{
		return true;
	}
	UE_LOG(LogAshfall, Warning, TEXT("Inventory of '%s' changed on a client; the server owns the content. Ignored."),
		*GetOwner()->GetName());
	return false;
}

void UAshfallInventoryComponent::OnRep_Items()
{
	Changed();
}

void UAshfallInventoryComponent::OnRep_Slots()
{
	Changed();
}

void UAshfallInventoryComponent::OnRep_Equipment()
{
	Changed();
}

const FAshfallItemStack* UAshfallInventoryComponent::Find(int32 Id) const
{
	return ItemList.Items.FindByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
}

const FAshfallItemStack* UAshfallInventoryComponent::FindAt(const FIntPoint& Cell) const
{
	return ItemList.Items.FindByPredicate([&Cell](const FAshfallItemStack& Stack)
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
	for (const FAshfallItemStack& Other : ItemList.Items)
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
	if (!CanChange())
	{
		return Stack.Count;
	}
	int32 Left = Stack.Count;
	bool bChanged = false;
	for (FAshfallItemStack& Other : ItemList.Items)
	{
		if (Left > 0 && Other.Item == Stack.Item && Other.Count < Stack.Item->MaxStack)
		{
			const int32 Moved = FMath::Min(Left, Stack.Item->MaxStack - Other.Count);
			Other.Count += Moved;
			ItemList.MarkItemDirty(Other);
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
		ItemList.MarkItemDirty(ItemList.Items.Add_GetRef(New));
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
	if (!Stack.IsValid() || !CanChange())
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
	ItemList.MarkItemDirty(ItemList.Items.Add_GetRef(New));
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Move(int32 Id, const FIntPoint& Cell, bool bRotated)
{
	if (!CanChange())
	{
		return false;
	}
	FAshfallItemStack* Stack = ItemList.Items.FindByPredicate([Id](const FAshfallItemStack& S) { return S.Id == Id; });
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
		FAshfallItemStack* Target = ItemList.Items.FindByPredicate([UnderId](const FAshfallItemStack& S) { return S.Id == UnderId; });
		Target->Count += Moved;
		ItemList.MarkItemDirty(*Target);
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
	ItemList.MarkItemDirty(*Stack);
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Remove(int32 Id, FAshfallItemStack& Out)
{
	if (!CanChange())
	{
		return false;
	}
	const int32 Index = ItemList.Items.IndexOfByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Out = ItemList.Items[Index];
	ItemList.Items.RemoveAt(Index);
	ItemList.MarkArrayDirty();
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Consume(int32 Id, int32 Amount)
{
	if (!CanChange())
	{
		return false;
	}
	const int32 Index = ItemList.Items.IndexOfByPredicate([Id](const FAshfallItemStack& Stack) { return Stack.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	ItemList.Items[Index].Count -= Amount;
	if (ItemList.Items[Index].Count <= 0)
	{
		ItemList.Items.RemoveAt(Index);
		ItemList.MarkArrayDirty();
	}
	else
	{
		ItemList.MarkItemDirty(ItemList.Items[Index]);
	}
	Changed();
	return true;
}

void UAshfallInventoryComponent::SetWorld(int32 Id, AActor* World)
{
	// not replicated, so no dirty mark
	if (FAshfallItemStack* Stack = ItemList.Items.FindByPredicate([Id](const FAshfallItemStack& S) { return S.Id == Id; }))
	{
		Stack->World = World;
	}
}

void UAshfallInventoryComponent::Clear()
{
	if (!CanChange())
	{
		return;
	}
	ItemList.Items.Reset();
	ItemList.MarkArrayDirty();
	Changed();
}

void UAshfallInventoryComponent::SetContent(const TArray<FAshfallItemStack>& Grid, const TArray<FAshfallItemStack>& Equipped)
{
	if (!CanChange())
	{
		return;
	}
	ItemList.Items.Reset();
	for (const FAshfallItemStack& Stack : Grid)
	{
		if (Stack.IsValid())
		{
			FAshfallItemStack New = Stack;
			New.World = nullptr;
			New.Id = NextId++;
			ItemList.Items.Add(New);
		}
	}
	ItemList.MarkArrayDirty();
	Equipment.SetNum(static_cast<int32>(EAshfallEquipSlot::Count));
	for (int32 Index = 0; Index < Equipment.Num(); ++Index)
	{
		Equipment[Index] = Equipped.IsValidIndex(Index) && Equipped[Index].IsValid() ? Equipped[Index] : FAshfallItemStack();
		Equipment[Index].Id = 0;
		Equipment[Index].World = nullptr;
	}
	Changed();
}

bool UAshfallInventoryComponent::SetSlot(int32 Index, const FAshfallItemStack& Stack)
{
	if (!CanChange() || !Slots.IsValidIndex(Index) || Slots[Index].IsValid() || !Stack.IsValid() || !Stack.Item->IsWeapon())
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
	if (!CanChange() || !Slots.IsValidIndex(Index) || !Slots[Index].IsValid())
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
	for (const FAshfallItemStack& Stack : ItemList.Items)
	{
		Total += Stack.IsValid() ? Stack.Item->Weight * Stack.Count : 0.f;
	}
	for (const FAshfallItemStack& Stack : Slots)
	{
		Total += Stack.IsValid() ? Stack.Item->Weight : 0.f;
	}
	for (const FAshfallItemStack& Stack : Equipment)
	{
		Total += Stack.IsValid() ? Stack.Item->Weight : 0.f;
	}
	return Total;
}

bool UAshfallInventoryComponent::UseItem(int32 Id)
{
	if (!CanChange())
	{
		return false;
	}
	AActor* Owner = GetOwner();
	const FAshfallItemStack* Stack = Find(Id);
	if (!Stack || !IsValid(Stack->Item) || !Stack->Item->bConsumable || !UAshfallHealthComponent::IsAliveActor(Owner))
	{
		return false;
	}
	UAshfallSurvivalStatsComponent* Stats = Owner->FindComponentByClass<UAshfallSurvivalStatsComponent>();
	if (!Stats || !Stats->ApplyItemEffects(Stack->Item))   // Stack is not used after this
	{
		return false;
	}
	return Consume(Id, 1);
}

void UAshfallInventoryComponent::DrainInto(UAshfallInventoryComponent* Target, TArray<FAshfallItemStack>& OutLeft)
{
	if (!Target || !CanChange())
	{
		return;
	}
	auto Pour = [&](const FAshfallItemStack& Stack)
	{
		if (!Stack.IsValid())
		{
			return;
		}
		const int32 Left = Target->Add(Stack);
		if (Left > 0)
		{
			FAshfallItemStack Rest = Stack;
			Rest.Count = Left;
			OutLeft.Add(Rest);
		}
	};
	const TArray<FAshfallItemStack> GridItems = ItemList.Items;   // Add on the target never touches this list
	for (const FAshfallItemStack& Stack : GridItems)
	{
		Pour(Stack);
	}
	for (const FAshfallItemStack& Stack : Equipment)
	{
		Pour(Stack);
	}
	for (const FAshfallItemStack& Stack : Slots)
	{
		Pour(Stack);
	}
	ItemList.Items.Reset();
	ItemList.MarkArrayDirty();
	for (FAshfallItemStack& Stack : Equipment)
	{
		Stack = FAshfallItemStack();
	}
	for (FAshfallItemStack& Stack : Slots)
	{
		Stack = FAshfallItemStack();
	}
	Changed();
}

AAshfallLootContainer* UAshfallInventoryComponent::ResolveOpenContainer(AActor* Candidate) const
{
	AAshfallLootContainer* Box = Cast<AAshfallLootContainer>(Candidate);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Box || !Pawn || bLocalView || !GetOwner()->HasAuthority() || !UAshfallHealthComponent::IsAliveActor(GetOwner()))
	{
		UE_LOG(LogAshfall, Warning, TEXT("Container request from '%s' refused: no valid container or pawn."), *GetNameSafe(GetOwner()));
		return nullptr;
	}
	if (!Box->IsLockedBy(Pawn->GetPlayerState()) || !Box->IsInReachOf(Pawn))
	{
		UE_LOG(LogAshfall, Warning, TEXT("Container request from '%s' refused: '%s' is not open for them or too far away."),
			*GetNameSafe(GetOwner()), *Box->GetName());
		return nullptr;
	}
	return Box;
}

bool UAshfallInventoryComponent::TakeOne(AAshfallLootContainer* Box, int32 Id, const FIntPoint& Cell, bool bRotated, bool bAutoPlace)
{
	UAshfallInventoryComponent* Content = Box->GetContents();
	FAshfallItemStack Taken;
	if (!Content || !Content->Remove(Id, Taken))
	{
		return false;
	}
	const int32 Total = Taken.Count;
	bool bGotIt = !bAutoPlace && Place(Taken, Cell, bRotated);
	if (!bGotIt)
	{
		const int32 Left = Add(Taken);
		if (Left > 0)
		{
			Taken.Count = Left;
			Content->Add(Taken);   // the space it came from is free again
			AAshfallPlayerController::SendNotice(GetOwner(), NSLOCTEXT("Ashfall", "BagFull", "Bag full"));
		}
		bGotIt = Left < Total;
	}
	return bGotIt;
}

void UAshfallInventoryComponent::Server_TakeFromContainer_Implementation(AActor* Container, int32 Id, FIntPoint Cell, bool bRotated, bool bAutoPlace)
{
	if (AAshfallLootContainer* Box = ResolveOpenContainer(Container))
	{
		TakeOne(Box, Id, Cell, bRotated, bAutoPlace);
	}
}

void UAshfallInventoryComponent::Server_PutIntoContainer_Implementation(AActor* Container, int32 Id, FIntPoint Cell, bool bRotated, bool bAutoPlace)
{
	AAshfallLootContainer* Box = ResolveOpenContainer(Container);
	UAshfallInventoryComponent* Content = Box ? Box->GetContents() : nullptr;
	FAshfallItemStack Moved;
	if (!Content || !Remove(Id, Moved))
	{
		return;
	}
	const int32 Total = Moved.Count;
	bool bGotIt = !bAutoPlace && Content->Place(Moved, Cell, bRotated);
	if (!bGotIt)
	{
		const int32 Left = Content->Add(Moved);
		if (Left > 0)
		{
			Moved.Count = Left;
			Add(Moved);   // back into the bag, where it came from
			AAshfallPlayerController::SendNotice(GetOwner(), NSLOCTEXT("Ashfall", "ContainerFull", "Container full"));
		}
		bGotIt = Left < Total;
	}
}

void UAshfallInventoryComponent::Server_TakeAllFromContainer_Implementation(AActor* Container)
{
	AAshfallLootContainer* Box = ResolveOpenContainer(Container);
	if (!Box || !Box->GetContents())
	{
		return;
	}
	TArray<int32> Ids;
	for (const FAshfallItemStack& Stack : Box->GetContents()->GetItems())
	{
		Ids.Add(Stack.Id);
	}
	for (const int32 Id : Ids)
	{
		TakeOne(Box, Id, FIntPoint::ZeroValue, false, true);   // what does not fit stays inside
	}
}

void UAshfallInventoryComponent::Server_EquipFromContainer_Implementation(AActor* Container, int32 Id, EAshfallEquipSlot Slot)
{
	AAshfallLootContainer* Box = ResolveOpenContainer(Container);
	UAshfallInventoryComponent* Content = Box ? Box->GetContents() : nullptr;
	const int32 SlotIndex = static_cast<int32>(Slot);
	if (!Content || !Equipment.IsValidIndex(SlotIndex))
	{
		return;
	}
	const FAshfallItemStack* Source = Content->Find(Id);
	if (!Source || !IsValid(Source->Item) || !Source->Item->CanEquipIn(Slot))
	{
		return;
	}
	FAshfallItemStack Piece = *Source;   // keeps the rounds of a gun
	Piece.Count = 1;
	Piece.Id = 0;
	Piece.World = nullptr;
	Piece.bRotated = false;
	const FAshfallItemStack Old = Equipment[SlotIndex];

	if (!Content->Consume(Id, 1))
	{
		return;
	}
	if (Old.IsValid())
	{
		FAshfallItemStack Back = Old;
		Back.Id = 0;
		if (Add(Back) > 0 && Content->Add(Back) > 0)
		{
			Content->Add(Piece);   // nowhere to put the old piece: the new one goes back into the container
			AAshfallPlayerController::SendNotice(GetOwner(), NSLOCTEXT("Ashfall", "BagFull", "Bag full"));
			return;
		}
	}
	Equipment[SlotIndex] = Piece;
	Changed();
}

bool UAshfallInventoryComponent::DropItem(int32 Id, int32 Count)
{
	AActor* Owner = GetOwner();
	if (bLocalView || !CanChange() || !IsValid(Owner) || !UAshfallHealthComponent::IsAliveActor(Owner))
	{
		return false;
	}
	const FAshfallItemStack* Stack = Find(Id);
	if (!Stack || !IsValid(Stack->Item))
	{
		return false;
	}
	FAshfallItemStack Dropped = *Stack;   // keeps the rounds of a gun
	Dropped.Count = FMath::Clamp(Count, 1, Stack->Count);

	UWorld* World = GetWorld();
	const FVector From = Owner->GetActorLocation();
	// a player drops where the camera looks (the body may face elsewhere while standing still)
	FRotator Facing = Owner->GetActorRotation();
	if (const APawn* Pawn = Cast<APawn>(Owner); Pawn && Pawn->Controller)
	{
		Facing = Pawn->GetControlRotation();
	}
	const FVector Forward = FRotator(0.f, Facing.Yaw, 0.f).Vector();
	FVector Target = From + Forward * DropDistanceCm;
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallDropTrace), false, Owner);
	if (World->LineTraceSingleByChannel(Wall, From, Target, ECC_Visibility, Params))
	{
		Target = Wall.ImpactPoint - Forward * DropWallClearanceCm;
	}
	if (!AAshfallItemPickup::SpawnAt(World, Dropped, Target, Owner->GetActorRotation().Yaw))
	{
		return false;
	}
	AshfallNoise::Report(this, Target, AshfallNoise::ItemDrop(), Owner);
	return Consume(Id, Dropped.Count);
}

const FAshfallItemStack& UAshfallInventoryComponent::GetEquipped(EAshfallEquipSlot Slot) const
{
	static const FAshfallItemStack None;
	const int32 Index = static_cast<int32>(Slot);
	return Equipment.IsValidIndex(Index) && Equipment[Index].IsValid() ? Equipment[Index] : None;
}

bool UAshfallInventoryComponent::SetEquippedLoaded(EAshfallEquipSlot Slot, int32 Loaded)
{
	const int32 SlotIndex = static_cast<int32>(Slot);
	if (!CanChange() || !Equipment.IsValidIndex(SlotIndex) || !Equipment[SlotIndex].IsValid())
	{
		return false;
	}
	Equipment[SlotIndex].Loaded = FMath::Max(0, Loaded);
	Changed();
	return true;
}

bool UAshfallInventoryComponent::HasEquippedTag(const FGameplayTag& Tag) const
{
	for (const FAshfallItemStack& Stack : Equipment)
	{
		if (Stack.IsValid() && Stack.Item->ItemTags.HasTag(Tag))
		{
			return true;
		}
	}
	return false;
}

bool UAshfallInventoryComponent::Equip(int32 Id, EAshfallEquipSlot Slot)
{
	const int32 SlotIndex = static_cast<int32>(Slot);
	if (!CanChange() || !Equipment.IsValidIndex(SlotIndex))
	{
		return false;
	}
	const FAshfallItemStack* Source = Find(Id);
	if (!Source || !IsValid(Source->Item) || !Source->Item->CanEquipIn(Slot) || !UAshfallHealthComponent::IsAliveActor(GetOwner()))
	{
		return false;
	}
	FAshfallItemStack Piece = *Source;
	Piece.Count = 1;
	Piece.Id = 0;
	Piece.World = nullptr;
	Piece.bRotated = false;
	const FAshfallItemStack Old = Equipment[SlotIndex];

	if (!Consume(Id, 1))   // Source is not used after this
	{
		return false;
	}
	if (Old.IsValid())
	{
		FAshfallItemStack Back = Old;
		Back.Id = 0;
		if (Add(Back) > 0)
		{
			Add(Piece);   // no room for the old piece: put the new one back where it was
			return false;
		}
	}
	Equipment[SlotIndex] = Piece;
	Changed();
	return true;
}

bool UAshfallInventoryComponent::Unequip(EAshfallEquipSlot Slot)
{
	const int32 SlotIndex = static_cast<int32>(Slot);
	if (!CanChange() || !Equipment.IsValidIndex(SlotIndex) || !Equipment[SlotIndex].IsValid())
	{
		return false;
	}
	FAshfallItemStack Piece = Equipment[SlotIndex];
	Piece.Id = 0;
	if (Add(Piece) > 0)
	{
		return false;   // grid is full
	}
	Equipment[SlotIndex] = FAshfallItemStack();
	Changed();
	return true;
}

bool UAshfallInventoryComponent::UnequipTo(EAshfallEquipSlot Slot, const FIntPoint& Cell, bool bRotated)
{
	const int32 SlotIndex = static_cast<int32>(Slot);
	if (!CanChange() || !Equipment.IsValidIndex(SlotIndex) || !Equipment[SlotIndex].IsValid())
	{
		return false;
	}
	FAshfallItemStack Piece = Equipment[SlotIndex];
	Piece.Id = 0;
	if (!Place(Piece, Cell, bRotated))
	{
		return false;
	}
	Equipment[SlotIndex] = FAshfallItemStack();
	Changed();
	return true;
}

void UAshfallInventoryComponent::Server_UnequipItemTo_Implementation(EAshfallEquipSlot Slot, FIntPoint Cell, bool bRotated)
{
	UnequipTo(Slot, Cell, bRotated);
}

void UAshfallInventoryComponent::Server_EquipItem_Implementation(int32 Id, EAshfallEquipSlot Slot)
{
	Equip(Id, Slot);
}

void UAshfallInventoryComponent::Server_UnequipItem_Implementation(EAshfallEquipSlot Slot)
{
	Unequip(Slot);
}

void UAshfallInventoryComponent::Server_MoveItem_Implementation(int32 Id, FIntPoint Cell, bool bRotated)
{
	Move(Id, Cell, bRotated);
}

void UAshfallInventoryComponent::Server_UseItem_Implementation(int32 Id)
{
	UseItem(Id);
}

void UAshfallInventoryComponent::Server_DropItem_Implementation(int32 Id, int32 Count)
{
	DropItem(Id, Count);
}

int32 UAshfallInventoryComponent::CountAmmo_Implementation(FName Caliber) const
{
	int32 Total = 0;
	for (const FAshfallItemStack& Stack : ItemList.Items)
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
	if (!CanChange())
	{
		return 0;
	}
	int32 Taken = 0;
	// from the back, so the stacks at the top of the grid stay full longest
	for (int32 i = ItemList.Items.Num() - 1; i >= 0 && Taken < Amount; --i)
	{
		FAshfallItemStack& Stack = ItemList.Items[i];
		if (!Stack.IsValid() || !Stack.Item->IsAmmo() || Stack.Item->Caliber != Caliber)
		{
			continue;
		}
		const int32 Moved = FMath::Min(Stack.Count, Amount - Taken);
		Stack.Count -= Moved;
		Taken += Moved;
		if (Stack.Count <= 0)
		{
			ItemList.Items.RemoveAt(i);
			ItemList.MarkArrayDirty();
		}
		else
		{
			ItemList.MarkItemDirty(Stack);
		}
	}
	if (Taken > 0)
	{
		Changed();
	}
	return Taken;
}

// ---------------------------------------------------------------- debug commands (not in shipping)

#if !UE_BUILD_SHIPPING
// Ashfall.DebugGiveItem <PlayerName|Index> <ItemName, part of the asset name> [Count] [equip]   (server only)
static FAutoConsoleCommandWithWorldAndArgs GDebugGiveItem(
	TEXT("Ashfall.DebugGiveItem"),
	TEXT("Server only. Usage: Ashfall.DebugGiveItem <PlayerName|Index> <ItemName> [Count] [equip]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2 || !World->GetGameState())
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugGiveItem <PlayerName|Index> <ItemName> [Count]"));
			return;
		}
		const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
		APlayerState* Found = nullptr;
		for (APlayerState* PS : Players)
		{
			if (PS && PS->GetPlayerName().Equals(Args[0], ESearchCase::IgnoreCase))
			{
				Found = PS;
				break;
			}
		}
		if (!Found && Args[0].IsNumeric() && Players.IsValidIndex(FCString::Atoi(*Args[0])))
		{
			Found = Players[FCString::Atoi(*Args[0])];
		}
		const APawn* Pawn = Found ? Found->GetPawn() : nullptr;
		UAshfallInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
		if (!Inventory)
		{
			UE_LOG(LogAshfall, Warning, TEXT("No player with an inventory named '%s'."), *Args[0]);
			return;
		}
		TArray<FAssetData> Assets;
		FAssetRegistryModule::GetRegistry().GetAssetsByClass(UAshfallItemDefinition::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Contains(Args[1], ESearchCase::IgnoreCase))
			{
				FAshfallItemStack Stack;
				Stack.Item = Cast<UAshfallItemDefinition>(Asset.GetAsset());
				Stack.Count = Args.Num() > 2 ? FMath::Max(1, FCString::Atoi(*Args[2])) : 1;
				const int32 Left = Inventory->Add(Stack);
				UE_LOG(LogAshfall, Log, TEXT("DebugGiveItem %s x%d: %d did not fit"), *Asset.AssetName.ToString(), Stack.Count, Left);
				if (Args.Num() > 3 && Args[3].Equals(TEXT("equip"), ESearchCase::IgnoreCase) && Stack.Item && Stack.Item->AllowedSlots.Num() > 0)
				{
					for (const FAshfallItemStack& InBag : Inventory->GetItems())   // the piece just added: put it into its first slot
					{
						if (InBag.Item == Stack.Item)
						{
							Inventory->Equip(InBag.Id, Stack.Item->AllowedSlots[0]);
							break;
						}
					}
				}
				return;
			}
		}
		UE_LOG(LogAshfall, Warning, TEXT("No item asset matches '%s'."), *Args[1]);
	}));

// Ashfall.DebugDropItem <PlayerName|Index> <ItemName> [Count]: the player drops the first matching stack in front of them   (server only)
static FAutoConsoleCommandWithWorldAndArgs GDebugDropItem(
	TEXT("Ashfall.DebugDropItem"),
	TEXT("Server only. Usage: Ashfall.DebugDropItem <PlayerName|Index> <ItemName> [Count]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2 || !World->GetGameState())
		{
			return;
		}
		const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
		const int32 Index = Args[0].IsNumeric() ? FCString::Atoi(*Args[0]) : 0;
		const APawn* Pawn = Players.IsValidIndex(Index) && Players[Index] ? Players[Index]->GetPawn() : nullptr;
		UAshfallInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
		if (!Inventory)
		{
			return;
		}
		for (const FAshfallItemStack& Stack : Inventory->GetItems())
		{
			if (Stack.Item && Stack.Item->GetName().Contains(Args[1], ESearchCase::IgnoreCase))
			{
				const int32 Count = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : Stack.Count;
				UE_LOG(LogAshfall, Log, TEXT("DebugDropItem %s x%d: %s"), *Stack.Item->GetName(), Count, Inventory->DropItem(Stack.Id, Count) ? TEXT("dropped") : TEXT("refused"));
				return;
			}
		}
	}));
#endif
