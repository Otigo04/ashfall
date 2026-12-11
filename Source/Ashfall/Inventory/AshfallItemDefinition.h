#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshfallItemDefinition.generated.h"

class UAshfallWeaponDefinition;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;
class UTexture2D;

/** Values a consumed item can change. The numbers stay hidden from the player (UI shows moodles). */
UENUM(BlueprintType)
enum class EAshfallItemStat : uint8
{
	/** Health points. Positive heals. */
	Health,
	/** Hunger need: 0 = full, 100 = starving. Negative feeds. */
	Hunger,
	/** Thirst need: 0 = quenched, 100 = parched. Negative quenches. */
	Thirst,
	/** Stamina points. Positive restores. */
	Stamina,
};

/** Where an item can be carried in the hands or on the body. Values index the equipment array. */
UENUM(BlueprintType)
enum class EAshfallEquipSlot : uint8
{
	/** Long gun or general back carry. */
	Back,
	Pistol,
	/** Main hand: melee weapon, tool. */
	Primary,
	/** Off hand: flashlight, lighter. */
	Secondary,
	Count UMETA(Hidden)
};

/** One change an item makes to one stat when it is used. Example: Hunger -30. */
USTRUCT(BlueprintType)
struct ASHFALL_API FAshfallItemEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") EAshfallItemStat Stat = EAshfallItemStat::Health;
	/** Signed change in the stat's own units, see EAshfallItemStat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float Amount = 0.f;
};

/** A separate piece of an item, such as a lid or cap, that sits on the body at a pivot. */
USTRUCT(BlueprintType)
struct ASHFALL_API FAshfallItemPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part") TObjectPtr<UStaticMesh> Mesh;
	/** Attach point in body space, in cm. The part's own origin is its hinge or thread. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Part") FVector PivotCm = FVector::ZeroVector;
};

/** What a melee weapon does. Set bEnabled on the item (Primary slot) and the player can swing it. */
USTRUCT(BlueprintType)
struct ASHFALL_API FAshfallMeleeStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee") bool bEnabled = false;
	/** Health taken from what one swing hits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float Damage = 40.f;
	/** How far in front of the chest the swing reaches (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float RangeCm = 150.f;
	/** Thickness of the swing (radius of the swept sphere, cm). Bigger forgives aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "1")) float RadiusCm = 40.f;
	/** Seconds from the button press to the hit (the wind-up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0.05")) float WindupSeconds = 0.45f;
	/** Seconds after the hit before the next swing may start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float RecoverSeconds = 0.75f;
	/** Stamina one swing costs. A swing needs stamina left and the player not exhausted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float StaminaCost = 14.f;
	/** How long a hit enemy is staggered (needs a target that implements the stagger interface, M5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float StaggerSeconds = 1.f;
	/** Speed a hit character is pushed away at (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0")) float KnockbackSpeed = 250.f;
	/** Noise of the swing. Empty = Noise.Melee. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (Categories = "Noise")) FGameplayTag NoiseTag;
};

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
	/** What kind of thing this is, e.g. Item.Consumable.Food. Used for filters, loot tables and recipes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (Categories = "Item")) FGameplayTagContainer ItemTags;
	/** Equipment slots this item can be put into. Empty = cannot be equipped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Equipment") TArray<EAshfallEquipSlot> AllowedSlots;
	/** Barter value of one piece in trade units (M8). 0 = cannot be sold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Economy", meta = (ClampMin = "0")) float BaseValue = 0.f;

	/** The item is used up (one piece per use) and applies its Effects. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") bool bConsumable = false;
	/** Seconds the use takes (eating, bandaging). 0 = instant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use", meta = (ClampMin = "0", EditCondition = "bConsumable")) float UseTimeSeconds = 0.f;
	/** What using one piece does. Applied by the server. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use", meta = (EditCondition = "bConsumable")) TArray<FAshfallItemEffect> Effects;

	/** Wears out with use (tools, weapons). Off for food and materials. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Durability") bool bHasDurability = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Durability", meta = (ClampMin = "1", EditCondition = "bHasDurability")) float MaxDurability = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") FLinearColor Tint = FLinearColor(0.09f, 0.1f, 0.11f);
	/** What lies on the floor. A skeletal mesh wins over a static one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<UStaticMesh> WorldMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<USkeletalMesh> WorldSkeletalMesh;
	/** Uniform size of the world mesh and its parts. Real item sizes read too small next to a 180 cm character, so loot is enlarged. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look", meta = (ClampMin = "0.1")) float WorldScale = 1.f;
	/** Lids and caps that belong on WorldMesh. Opening them later is code, the data stays here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TArray<FAshfallItemPart> WorldParts;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Look") TObjectPtr<USoundBase> Sound;

	/** Set for firearms: the item can go into a weapon slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") TObjectPtr<UAshfallWeaponDefinition> Weapon;
	/** Set bEnabled for melee weapons (crowbar, bat): the item can be swung from the Primary slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") FAshfallMeleeStats Melee;
	/** Ammunition: the calibre it is. Firearm: the calibre it takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Use") FName Caliber;
	/** Legacy alpha field. Converted into a Health effect on load, use Effects instead. */
	UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Use Effects with Stat = Health")) float HealAmount = 0.f;

	virtual void PostLoad() override;

	/** Sum of all effects on one stat. 0 when the item does not touch it. */
	UFUNCTION(BlueprintPure, Category = "Item") float GetEffectAmount(EAshfallItemStat Stat) const;
	UFUNCTION(BlueprintPure, Category = "Item") bool HasEffect(EAshfallItemStat Stat) const { return !FMath::IsNearlyZero(GetEffectAmount(Stat)); }
	UFUNCTION(BlueprintPure, Category = "Item") bool CanEquipIn(EAshfallEquipSlot Slot) const { return AllowedSlots.Contains(Slot); }
	UFUNCTION(BlueprintPure, Category = "Item") bool IsWeapon() const { return Weapon != nullptr; }
	UFUNCTION(BlueprintPure, Category = "Item") bool IsMelee() const { return Melee.bEnabled; }
	UFUNCTION(BlueprintPure, Category = "Item") bool IsAmmo() const { return !Weapon && !Caliber.IsNone(); }
};
