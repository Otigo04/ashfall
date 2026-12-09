#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AshfallEnemyCharacter.generated.h"

class UAshfallBarkComponent;
class UAshfallBloodComponent;
class UAshfallBodyLanguageComponent;
class UAshfallEnemyDefinition;
class UAshfallFootstepComponent;
class UAshfallHealthComponent;
class UAshfallLootComponent;
class UAshfallRagdollComponent;
class UAshfallWeaponComponent;
class UStaticMeshComponent;

/**
 * Body of an enemy: hidden mannequin with the modular parts from its definition, plus the shared health,
 * ragdoll, blood and weapon components. All decisions are made by AAshfallEnemyController.
 */
UCLASS()
class ASHFALL_API AAshfallEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AAshfallEnemyCharacter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") TObjectPtr<UAshfallEnemyDefinition> Definition;
	/** Walked in order, then again. Empty: wanders around the spawn point. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Enemy") TArray<TObjectPtr<AActor>> PatrolPoints;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;

private:
	void BuildBody();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallRagdollComponent> Ragdoll;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallBloodComponent> Blood;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallWeaponComponent> Weapons;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallFootstepComponent> Footsteps;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallBodyLanguageComponent> BodyLanguage;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallBarkComponent> Voice;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallLootComponent> Loot;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BodyParts;
};
