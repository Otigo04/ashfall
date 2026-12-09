#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Inventory/AshfallLootComponent.h"
#include "AshfallEnemyDefinition.generated.h"

class UAshfallWeaponDefinition;
class UStaticMesh;

/** One rigid body part of the modular character and the skeleton socket it hangs on. */
USTRUCT(BlueprintType)
struct FAshfallBodyPart
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") FName Socket;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") TObjectPtr<UStaticMesh> Mesh;
};

/** Everything that makes one kind of enemy: look, toughness, weapon and temperament (DA_Enemy_*). */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallEnemyDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look") TArray<FAshfallBodyPart> Parts;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat") TObjectPtr<UAshfallWeaponDefinition> Weapon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat") float MaxHealth = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat") float DamageScale = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat") float SpreadScale = 1.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement") float PatrolSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement") float CombatSpeed = 430.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement") float AimWalkSpeed = 210.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Senses") float SightRange = 2200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Senses") float SightHalfAngle = 65.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Senses") float HearingRange = 3000.f;
	/** Time between noticing the player and acting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Senses") float ReactionTime = 0.5f;

	/** Rounds per burst. An automatic weapon holds the trigger for them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") FIntPoint BurstShots = FIntPoint(2, 4);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") FVector2D ShotInterval = FVector2D(0.35f, 0.6f);
	/** Pause between two bursts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") FVector2D BurstPause = FVector2D(0.35f, 0.7f);
	/** Seconds spent out of cover shooting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") FVector2D PeekTime = FVector2D(2.f, 3.2f);
	/** A cover spot is kept at least this long before the enemy thinks about moving up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") float CoverCommitTime = 10.f;
	/** Seconds spent behind cover between two peeks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") FVector2D HideTime = FVector2D(0.9f, 2.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper") float PreferredDistance = 900.f;
	/** Chance after a peek, once the commit time is over, to move to a closer cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Temper", meta = (ClampMin = "0", ClampMax = "1"))
	float PushChance = 0.15f;

	/** Chance, each time it thinks about it, to go around the target while an ally keeps it busy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics", meta = (ClampMin = "0", ClampMax = "1"))
	float FlankChance = 0.5f;
	/** Chance to rush when the target reloads or is badly hurt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics", meta = (ClampMin = "0", ClampMax = "1"))
	float RushChance = 0.6f;
	/** Below this share of health it falls back to a more distant cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics", meta = (ClampMin = "0", ClampMax = "1"))
	float RetreatHealthShare = 0.3f;
	/** How readily it notices the crosshair on itself and gets out of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics", meta = (ClampMin = "0", ClampMax = "1"))
	float CrosshairAwareness = 0.7f;
	/** The aim improves while the target stays visible: spread multiplier at first sight ... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics") float FirstSightSpread = 1.7f;
	/** ... and after AimSettleTime seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics") float SettledSpread = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics") float AimSettleTime = 1.4f;
	/** How often a patrol stops for a chat with an ally. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Tactics", meta = (ClampMin = "0", ClampMax = "1"))
	float Chattiness = 0.5f;

	/** The item the dropped gun becomes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Loot") TObjectPtr<UAshfallItemDefinition> WeaponItem;
	/** What can be found when searching the body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Loot") TArray<FAshfallLootEntry> Loot;
};
