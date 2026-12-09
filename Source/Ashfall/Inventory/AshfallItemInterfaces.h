#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallItemInterfaces.generated.h"

class UAshfallInventoryComponent;
class UAshfallWeaponDefinition;

UINTERFACE(BlueprintType)
class UAshfallAmmoSourceInterface : public UInterface
{
	GENERATED_BODY()
};

/** Where a firearm gets its spare rounds from. */
class IAshfallAmmoSourceInterface
{
	GENERATED_BODY()

public:
	/** False: this component does not feed weapons (a corpse, the ground). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Inventory") bool SuppliesWeapons() const;
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Inventory") int32 CountAmmo(FName Caliber) const;
	/** Removes up to Amount rounds and returns how many it were. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Inventory") int32 TakeAmmo(FName Caliber, int32 Amount);
};

UINTERFACE(BlueprintType)
class UAshfallWeaponHolderInterface : public UInterface
{
	GENERATED_BODY()
};

/** Something with numbered weapon slots. The inventory fills them without knowing how weapons work. */
class IAshfallWeaponHolderInterface
{
	GENERATED_BODY()

public:
	/** Weapon may be null to empty the slot. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Inventory")
	void SetSlotWeapon(int32 Slot, UAshfallWeaponDefinition* Weapon, int32 Loaded, FName Caliber);
	/** Rounds in the magazine of that slot. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Inventory") int32 GetSlotLoaded(int32 Slot) const;
};

UINTERFACE(BlueprintType)
class UAshfallLootSourceInterface : public UInterface
{
	GENERATED_BODY()
};

/** A component whose content can be searched: a body, later a crate. */
class IAshfallLootSourceInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Loot") bool CanBeLooted() const;
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Loot") FText GetLootName() const;
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Loot") FVector GetLootLocation() const;
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Loot") UAshfallInventoryComponent* GetLootContainer();
};
