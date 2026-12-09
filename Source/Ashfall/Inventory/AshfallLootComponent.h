#pragma once

#include "CoreMinimal.h"
#include "Combat/AshfallHealthComponent.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallLootComponent.generated.h"

class UAshfallItemDefinition;
class UAshfallWeaponDefinition;
class UMeshComponent;

/** One possible find on a body. */
USTRUCT(BlueprintType)
struct FAshfallLootEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") TObjectPtr<UAshfallItemDefinition> Item = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1")) int32 Min = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1")) int32 Max = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0", ClampMax = "1")) float Chance = 1.f;
};

/**
 * Content of a character that can be searched once its health component reports death. The gun it drops becomes a
 * pickup of its own, with the rounds that were left in it.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallLootComponent : public UAshfallInventoryComponent, public IAshfallLootSourceInterface
{
	GENERATED_BODY()

public:
	UAshfallLootComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") TArray<FAshfallLootEntry> Table;
	/** The item the dropped gun turns into. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") TObjectPtr<UAshfallItemDefinition> WeaponItem;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") FText LootName;

	virtual bool CanBeLooted_Implementation() const override { return bDead; }
	virtual FText GetLootName_Implementation() const override { return LootName; }
	virtual FVector GetLootLocation_Implementation() const override;
	virtual UAshfallInventoryComponent* GetLootContainer_Implementation() override { return this; }

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleWeaponDropped(UAshfallWeaponDefinition* Weapon, int32 Loaded, UPrimitiveComponent* Body, UMeshComponent* Mesh);

	bool bDead = false;
};
