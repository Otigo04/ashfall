#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemInterfaces.h"
#include "AshfallInventoryComponent.generated.h"

class UAshfallItemDefinition;
class AAshfallLootContainer;

/**
 * One item (or stack) somewhere: in a grid, in a weapon slot or on the floor. A fast array item, so a change of one
 * stack only sends that stack.
 */
USTRUCT(BlueprintType)
struct FAshfallItemStack : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") TObjectPtr<UAshfallItemDefinition> Item = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") int32 Count = 1;
	/** Firearms: rounds in the magazine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") int32 Loaded = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Item") FIntPoint Cell = FIntPoint(0, 0);
	UPROPERTY(BlueprintReadOnly, Category = "Item") bool bRotated = false;
	/** Unique inside its container, given by the container. */
	UPROPERTY(BlueprintReadOnly, Category = "Item") int32 Id = 0;
	/** Ground containers: the actor in the world this entry stands for. Local only. */
	UPROPERTY(NotReplicated, Transient) TWeakObjectPtr<AActor> World;

	bool IsValid() const { return Item != nullptr && Count > 0; }
	/** Width and height in cells as it lies right now. */
	FIntPoint Footprint() const;
};

/** The grid content as a fast array. */
USTRUCT()
struct FAshfallItemList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY() TArray<FAshfallItemStack> Items;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FAshfallItemStack, FAshfallItemList>(Items, DeltaParms, *this);
	}
};

template<>
struct TStructOpsTypeTraits<FAshfallItemList> : public TStructOpsTypeTraitsBase2<FAshfallItemList>
{
	enum { WithNetDeltaSerializer = true };
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAshfallOnInventoryChanged);

/**
 * A grid of items, "tetris" style. Used for the backpack, the content of a body and the floor around the player.
 * Optionally has weapon slots, which it forwards to the IAshfallWeaponHolderInterface component of its owner.
 *
 * Authority: only the server changes the content (every mutating function refuses on a client). Content and slots
 * replicate to the owning player only. The owner asks for changes with the Server_ requests, the server checks them.
 * bLocalView marks a grid that is just a display list built on one machine (the floor around the player).
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallInventoryComponent : public UActorComponent, public IAshfallAmmoSourceInterface
{
	GENERATED_BODY()

public:
	UAshfallInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory") FIntPoint GridSize = FIntPoint(7, 8);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory") int32 WeaponSlots = 0;
	/** Dropped items land this far in front of the owner (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Drop", meta = (ClampMin = "0")) float DropDistanceCm = 140.f;
	/** A wall in the way keeps the dropped item this far in front of it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Drop", meta = (ClampMin = "0")) float DropWallClearanceCm = 25.f;
	/** Weapons reload from the ammunition in this grid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory") bool bSuppliesWeapons = false;
	/** A display list that exists on one machine only: not replicated, any machine may change it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory") bool bLocalView = false;
	/** Put into the grid when the game starts (server). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Start") TArray<FAshfallItemStack> StartItems;
	/** Put into the weapon slots when the game starts (index = slot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Start") TArray<TObjectPtr<UAshfallItemDefinition>> StartWeapons;

	/** Server: after each change. Owner: when a change arrives. */
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FAshfallOnInventoryChanged OnChanged;

	const TArray<FAshfallItemStack>& GetItems() const { return ItemList.Items; }
	const FAshfallItemStack* Find(int32 Id) const;
	const FAshfallItemStack* FindAt(const FIntPoint& Cell) const;
	/** The weapon slot content with the rounds the weapon has right now; invalid stack if empty. */
	FAshfallItemStack GetSlot(int32 Index) const;

	/** Would an item of this footprint fit with its top left corner on Cell? IgnoreId: the item being moved. */
	bool IsFree(const FIntPoint& Cell, const FIntPoint& Footprint, int32 IgnoreId = 0) const;
	/** First free place, upright first, then rotated. */
	bool FindSpace(const UAshfallItemDefinition* Item, FIntPoint& OutCell, bool& bOutRotated, bool bPreferRotated = false) const;

	// ---- Changes: server only (or bLocalView). Each returns false / the unplaced count and changes nothing if refused.
	/** Tops up stacks, then takes free cells. Returns how many pieces did not fit (0 = all in). */
	UFUNCTION(BlueprintCallable, Category = "Inventory") int32 Add(const FAshfallItemStack& Stack);
	/** Exactly there. Returns false if the cells are taken. */
	bool Place(const FAshfallItemStack& Stack, const FIntPoint& Cell, bool bRotated);
	/** Move or rotate an item inside this grid; onto a stack of the same item it merges. */
	bool Move(int32 Id, const FIntPoint& Cell, bool bRotated);
	bool Remove(int32 Id, FAshfallItemStack& Out);
	/** Lowers the count of a stack, removing it at zero. */
	bool Consume(int32 Id, int32 Amount);
	void SetWorld(int32 Id, AActor* World);
	void Clear();

	/** Fills an empty weapon slot. */
	bool SetSlot(int32 Index, const FAshfallItemStack& Stack);
	/** Empties a slot; the rounds in the magazine come with the item. */
	bool TakeSlot(int32 Index, FAshfallItemStack& Out);

	// ---- Equipment (hands and body). One piece per slot, replicated to the owner.
	const FAshfallItemStack& GetEquipped(EAshfallEquipSlot Slot) const;
	bool HasEquippedTag(const FGameplayTag& Tag) const;
	/** Server: sets the rounds in the magazine of the weapon in this slot (a gun fires, is reloaded). */
	bool SetEquippedLoaded(EAshfallEquipSlot Slot, int32 Loaded);
	/** Server: moves one piece from the grid into the slot; a piece already there goes back into the grid. */
	bool Equip(int32 Id, EAshfallEquipSlot Slot);
	/** Server: moves the slot content into the grid (first free place). False if the grid is full. */
	bool Unequip(EAshfallEquipSlot Slot);
	/** Server: moves the slot content to exactly this grid cell. False if the cells are taken. */
	bool UnequipTo(EAshfallEquipSlot Slot, const FIntPoint& Cell, bool bRotated);

	/** Server: eats / drinks / applies one piece of an item of this grid to the owner and uses it up. */
	bool UseItem(int32 Id);
	/** Server: puts Count pieces of an item of this grid on the floor in front of the owner as a pickup. */
	bool DropItem(int32 Id, int32 Count);
	/** All equipment slots (index = EAshfallEquipSlot), for saving. */
	const TArray<FAshfallItemStack>& GetEquipment() const { return Equipment; }
	/** Server (loading a save): replaces the whole content. Grid pieces keep their Cell and rotation, Equipped is indexed by EAshfallEquipSlot. */
	void SetContent(const TArray<FAshfallItemStack>& Grid, const TArray<FAshfallItemStack>& Equipped);
	/** Server: moves everything (grid, equipment, weapon slots) into Target. Pieces that did not fit go to OutLeft. */
	void DrainInto(UAshfallInventoryComponent* Target, TArray<FAshfallItemStack>& OutLeft);

	// ---- Requests from the owning player; the server validates everything again.
	UFUNCTION(Server, Reliable) void Server_MoveItem(int32 Id, FIntPoint Cell, bool bRotated);
	UFUNCTION(Server, Reliable) void Server_UseItem(int32 Id);
	UFUNCTION(Server, Reliable) void Server_DropItem(int32 Id, int32 Count);
	/** Container the owner has open (locked for them): one item to a grid cell, or to the first free place if bAutoPlace. */
	UFUNCTION(Server, Reliable) void Server_TakeFromContainer(AActor* Container, int32 Id, FIntPoint Cell, bool bRotated, bool bAutoPlace);
	UFUNCTION(Server, Reliable) void Server_PutIntoContainer(AActor* Container, int32 Id, FIntPoint Cell, bool bRotated, bool bAutoPlace);
	/** Takes everything that fits. */
	UFUNCTION(Server, Reliable) void Server_TakeAllFromContainer(AActor* Container);
	/** Container the owner has open: one piece straight into an equipment slot. A piece already there goes to the bag, else the container. */
	UFUNCTION(Server, Reliable) void Server_EquipFromContainer(AActor* Container, int32 Id, EAshfallEquipSlot Slot);
	UFUNCTION(Server, Reliable) void Server_EquipItem(int32 Id, EAshfallEquipSlot Slot);
	UFUNCTION(Server, Reliable) void Server_UnequipItem(EAshfallEquipSlot Slot);
	UFUNCTION(Server, Reliable) void Server_UnequipItemTo(EAshfallEquipSlot Slot, FIntPoint Cell, bool bRotated);

	UFUNCTION(BlueprintPure, Category = "Inventory") float GetWeight() const;

	virtual bool SuppliesWeapons_Implementation() const override { return bSuppliesWeapons; }
	virtual int32 CountAmmo_Implementation(FName Caliber) const override;
	virtual int32 TakeAmmo_Implementation(FName Caliber, int32 Amount) override;

protected:
	virtual void BeginPlay() override;

	/** Who gets the grid content: the owner only (a player's bag) or everybody (a container, see UAshfallContainerComponent). */
	ELifetimeCondition ContentCondition = COND_OwnerOnly;

private:
	/** The container if the owner has it open (locked for them), is alive and close enough; otherwise null (and a log line). */
	AAshfallLootContainer* ResolveOpenContainer(AActor* Candidate) const;
	bool TakeOne(AAshfallLootContainer* Box, int32 Id, const FIntPoint& Cell, bool bRotated, bool bAutoPlace);
	void Changed();
	/** False (with a log line) on a client: the server owns the content. */
	bool CanChange() const;
	UActorComponent* Holder() const;

	UFUNCTION() void OnRep_Items();
	UFUNCTION() void OnRep_Slots();
	UFUNCTION() void OnRep_Equipment();

	UPROPERTY(ReplicatedUsing = OnRep_Items) FAshfallItemList ItemList;
	UPROPERTY(ReplicatedUsing = OnRep_Slots) TArray<FAshfallItemStack> Slots;
	/** Indexed by EAshfallEquipSlot. */
	UPROPERTY(ReplicatedUsing = OnRep_Equipment) TArray<FAshfallItemStack> Equipment;
	int32 NextId = 1;
};
