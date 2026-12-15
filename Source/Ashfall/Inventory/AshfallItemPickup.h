#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Player/AshfallInteractable.h"
#include "AshfallItemPickup.generated.h"

class UBoxComponent;
class UMeshComponent;

/**
 * An item lying in the world. Place it in a level and set Stack, or spawn it with SpawnAt (the server does that when
 * a player drops something). The player aims at it and presses the interact key: the server puts it into the bag
 * of that player (whatever does not fit stays lying there).
 * Replicated: the stack replicates once, so every machine builds the same look. SpawnCarried (alpha, a gun riding on
 * a falling body) stays local.
 */
UCLASS()
class ASHFALL_API AAshfallItemPickup : public AActor, public IAshfallInteractable
{
	GENERATED_BODY()

public:
	AAshfallItemPickup();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_Stack, Category = "Pickup") FAshfallItemStack Stack;
	/** The aim box is at least this big (half size, cm), so small items are easy to hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup", meta = (ClampMin = "1")) float MinAimExtentCm = 14.f;

	// IAshfallInteractable
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override;
	virtual void Interact_Implementation(APawn* Interactor) override;
	virtual FGameplayTag GetInteractionTag_Implementation() const override;

	/** Lays the item flat on the floor below Location. */
	static AAshfallItemPickup* SpawnAt(UWorld* World, const FAshfallItemStack& Stack, const FVector& Location, float Yaw);
	/** For something already falling (the gun of a dead enemy): rides on that physics body and uses its mesh. */
	static AAshfallItemPickup* SpawnCarried(const FAshfallItemStack& Stack, UPrimitiveComponent* Body, UMeshComponent* Mesh);

	/** True for a pickup that was placed in a level; false for one that was dropped or spawned during play. */
	bool IsLevelPlaced() const { return !bSpawnedInGame; }
	/** True while it rides on a falling body (a dead enemy's gun); that one is not saved. */
	bool IsCarried() const { return CarrierBody != nullptr; }
	/** Server, loading a save: what is left of a level-placed pickup. */
	void RestoreStack(const FAshfallItemStack& NewStack);
	/** Removes the item from the world, including a borrowed mesh and body. */
	void Consume();

protected:
	virtual void BeginPlay() override;

private:
	void BuildVisual();
	bool bSpawnedInGame = false;
	UFUNCTION() void OnRep_Stack();

	UPROPERTY(VisibleAnywhere, Category = "Pickup") TObjectPtr<USceneComponent> Root;
	/** What the interaction trace hits. Sized to the look in BuildVisual. */
	UPROPERTY(VisibleAnywhere, Category = "Pickup") TObjectPtr<UBoxComponent> AimBox;
	UPROPERTY(Transient) TObjectPtr<UMeshComponent> Visual;
	UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> CarrierBody;
	UPROPERTY(Transient) TObjectPtr<UMeshComponent> CarrierMesh;
};
