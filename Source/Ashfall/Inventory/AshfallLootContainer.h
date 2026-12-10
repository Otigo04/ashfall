#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/AshfallInteractable.h"
#include "AshfallLootContainer.generated.h"

class APlayerState;
class UAshfallContainerComponent;
class UAshfallInventoryComponent;
class UAshfallLootTable;
class UBoxComponent;
class UStaticMeshComponent;

/**
 * A crate, locker or the bag a dead player leaves behind. The player aims at it and presses the interact key; the
 * server then locks it for that player (nobody else can open it meanwhile), the owning client opens the loot panel
 * next to the bag. Items move with the Server_TakeFromContainer / Server_PutIntoContainer requests of the player's
 * inventory component. The lock ends when the player closes the screen, walks away, dies or leaves.
 *
 * Replication: the content (a UAshfallContainerComponent) replicates to everybody in range, the lock (a player state)
 * too, so the prompt can say "in use". Nothing ticks: a timer watches the lock.
 */
UCLASS()
class ASHFALL_API AAshfallLootContainer : public AActor, public IAshfallInteractable
{
	GENERATED_BODY()

public:
	AAshfallLootContainer();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Shown as the panel title and in the prompt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container") FText ContainerName;
	/** Rolled once on the server when the world starts. Leave empty for a container that starts empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container") TObjectPtr<UAshfallLootTable> LootTable;
	/** The lock ends when the player is farther than this from the container (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container", meta = (ClampMin = "50")) float ReleaseDistanceCm = 420.f;
	/** How often the server checks the lock (a timer, not tick). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container", meta = (ClampMin = "0.1")) float LockCheckSeconds = 0.5f;
	/** Grid of a death bag; it has to hold everything a player can carry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Death Bag") FIntPoint DeathBagGridSize = FIntPoint(10, 10);
	/** Size of the death bag compared to the crate mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Container|Death Bag", meta = (ClampMin = "0.1")) FVector DeathBagScale = FVector(0.45f, 0.35f, 0.3f);

	UAshfallContainerComponent* GetContents() const { return Contents; }
	FText GetTitle() const;
	bool IsDeathBag() const { return bDeathBag; }
	bool IsLocked() const { return LockedBy != nullptr; }
	bool IsLockedBy(const APlayerState* Player) const { return Player && LockedBy == Player; }
	/** Server: is this pawn close enough to keep using the container? */
	bool IsInReachOf(const AActor* Pawn) const;

	/** Server: ends the lock. A death bag that is empty then removes itself. */
	void Release();

	/** Server: a bag at Where with everything the dead player carried. Null if there was nothing. */
	static AAshfallLootContainer* SpawnDeathBag(UWorld* World, const FVector& Where, UAshfallInventoryComponent* From);

	// IAshfallInteractable
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override;
	virtual void Interact_Implementation(APawn* Interactor) override;
	virtual FGameplayTag GetInteractionTag_Implementation() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyLook();
	void CheckLock();
	/** Server: ends the lock and tells the owning client to close the panel. */
	void ForceRelease();
	void RemoveIfSpent();

	UFUNCTION() void OnRep_DeathBag();

	UPROPERTY(VisibleAnywhere, Category = "Container") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Container") TObjectPtr<UStaticMeshComponent> Mesh;
	/** What the interaction trace hits; fitted to the mesh. */
	UPROPERTY(VisibleAnywhere, Category = "Container") TObjectPtr<UBoxComponent> AimBox;
	UPROPERTY(VisibleAnywhere, Category = "Container") TObjectPtr<UAshfallContainerComponent> Contents;

	UPROPERTY(Replicated) TObjectPtr<APlayerState> LockedBy;
	UPROPERTY(ReplicatedUsing = OnRep_DeathBag) bool bDeathBag = false;

	FTimerHandle LockTimer;
};
