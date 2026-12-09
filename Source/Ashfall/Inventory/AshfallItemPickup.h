#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallItemPickup.generated.h"

class UBoxComponent;
class UMeshComponent;

/**
 * An item lying in the world. Place it in a level and set Stack, or spawn it with SpawnAt / SpawnCarried.
 * Not replicated: single player.
 */
UCLASS()
class ASHFALL_API AAshfallItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AAshfallItemPickup();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") FAshfallItemStack Stack;

	/** Lays the item flat on the floor below Location. */
	static AAshfallItemPickup* SpawnAt(UWorld* World, const FAshfallItemStack& Stack, const FVector& Location, float Yaw);
	/** For something already falling (the gun of a dead enemy): rides on that physics body and uses its mesh. */
	static AAshfallItemPickup* SpawnCarried(const FAshfallItemStack& Stack, UPrimitiveComponent* Body, UMeshComponent* Mesh);

	/** Removes the item from the world, including a borrowed mesh and body. */
	void Consume();

protected:
	virtual void BeginPlay() override;

private:
	void BuildVisual();

	UPROPERTY(VisibleAnywhere, Category = "Pickup") TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TObjectPtr<UMeshComponent> Visual;
	UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> CarrierBody;
	UPROPERTY(Transient) TObjectPtr<UMeshComponent> CarrierMesh;
};
