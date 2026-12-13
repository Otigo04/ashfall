#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombiePopulation.h"
#include "AshfallZombieSubsystem.generated.h"


/**
 * Knows every zombie and zombie area of a world (server only). One timer for all of them decides who sleeps and lets
 * planned zombies become real, so nothing has to search the world or tick for that.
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
	void Register(AAshfallZombiePopulation* Population) { Populations.AddUnique(Population); }
	void Unregister(AAshfallZombiePopulation* Population) { Populations.Remove(Population); }

	/** All zombies, also dead and sleeping ones. */
	const TArray<TWeakObjectPtr<AAshfallZombieCharacter>>& GetZombies() const { return Zombies; }
	int32 CountAlive() const;
	/** Zombies that are decided but do not exist yet. */
	int32 CountPlanned() const;

	/** The bodies of all living or downed players: what keeps zombies awake and brings planned ones to life. */
	static TArray<APawn*> PlayerBodies(const UWorld* World);

private:
	void Update();

	TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Zombies;
	TArray<TWeakObjectPtr<AAshfallZombiePopulation>> Populations;
	FTimerHandle UpdateTimer;
};
