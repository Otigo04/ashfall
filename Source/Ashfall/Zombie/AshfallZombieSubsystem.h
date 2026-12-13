#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieSpawner.h"
#include "AshfallZombieSubsystem.generated.h"


/**
 * Knows every zombie and spawner of a world (server only). One timer for all of them decides who sleeps and lets the
 * spawners fill up, so nothing has to search the world or tick for that.
 */
UCLASS()
class ASHFALL_API UAshfallZombieSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	void Register(AAshfallZombieCharacter* Zombie) { Zombies.AddUnique(Zombie); }
	void Unregister(AAshfallZombieCharacter* Zombie) { Zombies.Remove(Zombie); }
	void Register(AAshfallZombieSpawner* Spawner) { Spawners.AddUnique(Spawner); }
	void Unregister(AAshfallZombieSpawner* Spawner) { Spawners.Remove(Spawner); }

	/** All zombies, also dead and sleeping ones. */
	const TArray<TWeakObjectPtr<AAshfallZombieCharacter>>& GetZombies() const { return Zombies; }
	int32 CountAlive() const;

	/** The bodies of all living or downed players: what keeps zombies awake and sets spawners off. */
	static TArray<APawn*> PlayerBodies(const UWorld* World);

private:
	void Update();

	TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Zombies;
	TArray<TWeakObjectPtr<AAshfallZombieSpawner>> Spawners;
	FTimerHandle UpdateTimer;
};
