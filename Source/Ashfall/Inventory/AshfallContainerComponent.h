#pragma once

#include "CoreMinimal.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallContainerComponent.generated.h"

/**
 * The content of a crate, locker or dropped bag. Same grid as the player's bag, but its content replicates to everybody
 * who can see the actor (a container belongs to the world, not to one player). Who may touch it is decided by the lock
 * of the owning AAshfallLootContainer, not by network ownership.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallContainerComponent : public UAshfallInventoryComponent
{
	GENERATED_BODY()

public:
	UAshfallContainerComponent();
};
