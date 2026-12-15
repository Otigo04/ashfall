#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallSaveable.generated.h"

UINTERFACE(MinimalAPI)
class UAshfallSaveable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Put this on any actor that has state which has to survive a save (a campfire with burn time, a trap, a vehicle ...).
 * The save system then does the rest, nothing else has to be wired:
 *
 *  - every UPROPERTY marked `SaveGame` of the actor is written and read back (that is all most actors need),
 *  - an actor placed in a level is found again by its name, one that was spawned during play is spawned again
 *    (same class, same transform) before it begins play, so BeginPlay already sees the saved values,
 *  - what is not a plain property (a component's state, a tag, a TMap of pointers) goes through SaveExtra / LoadExtra.
 *
 * The actor must be able to be spawned by class alone (no required parameters before BeginPlay). Not every actor
 * needs this: the ones the world rebuilds from other data (a chest, the boards of a wall) are saved by their owner.
 * Test it with Ashfall.DumpWorld (shows the saved actors) and the two-run check in docs/milestones/M7_Speichern_und_Laden.md.
 */
class ASHFALL_API IAshfallSaveable
{
	GENERATED_BODY()

public:
	/** Return false to leave this actor out of a save (broken, a leftover, not worth keeping). */
	virtual bool ShouldBeSaved() const { return true; }

	/**
	 * For an actor placed in a level: true removes it when it loads a save that does not list it (a pickup that was taken,
	 * a destroyed prop). False keeps it as the level has it. Spawned actors are not affected.
	 */
	virtual bool RemoveWhenMissingFromSave() const { return false; }

	/** Writes what UPROPERTY(SaveGame) cannot reach. Called right after the properties. */
	virtual void SaveExtra(FArchive& Ar) {}
	/** Reads back what SaveExtra wrote, in the same order. Called right after the properties, before BeginPlay for spawned actors. */
	virtual void LoadExtra(FArchive& Ar) {}

	/** Server: everything is read back and the actor has begun play. Rebuild visuals and timers here. */
	virtual void OnLoadedFromSave() {}
};
