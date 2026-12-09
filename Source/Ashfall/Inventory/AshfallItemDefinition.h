#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AshfallItemDefinition.generated.h"

class UAshfallWeaponDefinition;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;
class UTexture2D;

/** Everything about one kind of item. A new item is a new data asset, no code. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") FText ShortName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (MultiLine = true)) FText Description;
	/** Cells it covers in a grid, width x height, before rotating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Grid") FIntPoint Size = FIntPoint(1, 1);
	/** 1 = does not stack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Grid", meta = (ClampMin = "1")) int32 MaxStack = 1;
	/** Kilograms per piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item") float Weight = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") FLinearColor Tint = FLinearColor(0.09f, 0.1f, 0.11f);
	/** What lies on the floor. A skeletal mesh wins over a static one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<UStaticMesh> WorldMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<USkeletalMesh> WorldSkeletalMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<USoundBase> Sound;

	/** Set for firearms: the item can go into a weapon slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") TObjectPtr<UAshfallWeaponDefinition> Weapon;
	/** Ammunition: the calibre it is. Firearm: the calibre it takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") FName Caliber;
	/** Medical items: health given back by using one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") float HealAmount = 0.f;

	UFUNCTION(BlueprintPure, Category = "Item") bool IsWeapon() const { return Weapon != nullptr; }
	UFUNCTION(BlueprintPure, Category = "Item") bool IsAmmo() const { return !Weapon && !Caliber.IsNone(); }
};
