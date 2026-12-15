#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshfallSaveSubsystem.generated.h"

class AController;
class APlayerController;
class APlayerState;
class UAshfallSaveGame;
struct FAshfallSavedItem;
struct FAshfallItemStack;
struct FAshfallPlayerProfile;

/**
 * Saving and loading for the host's world (one subsystem per game world; it only acts on the server).
 * Players are saved as profiles by key (see GetPlayerKey), the world as it is (M7b onwards). The slot is read once, when
 * it is first needed, and kept in memory; a save writes the whole thing again.
 */
UCLASS()
class ASHFALL_API UAshfallSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAshfallSaveSubsystem* Get(const UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Server: writes everything to the slot. Returns false (with a log line) if it did not happen. */
	bool SaveNow(const TCHAR* Reason);
	/** Server: deletes the slot and forgets what was loaded. */
	void DeleteSave();
	/** Server: a player is about to leave (their body still exists): keep their profile and write the save. */
	void OnPlayerLeaving(AController* Player);
	/** Server: everybody is dead and the run starts over. */
	void OnGroupWiped();
	/** Server: gives a player who just joined what the save has for them, as soon as their body is up and has started play. */
	void RestoreProfileWhenReady(APlayerController* Player);

	/** Stable name of a player inside the save: the unique id of a real online service, otherwise the guest name. */
	FString GetPlayerKey(const APlayerState* Player) const;
	/** The loaded save, or null if there is none (yet). */
	const UAshfallSaveGame* GetLoadedSave() const { return Save; }
	/** Reads the world (pieces, boards, containers, items on the ground) into the save. */
	void CaptureWorld(UAshfallSaveGame& Into) const;
	/** Reads the actors that implement IAshfallSaveable. */
	void CaptureActors(UAshfallSaveGame& Into) const;
	/** What would be saved for this player right now. */
	FAshfallPlayerProfile CaptureProfile(const AController* Player) const;
	/** Writes what the save holds, for logs. */
	FString Describe() const;

private:
	bool IsServer() const;
	UAshfallSaveGame* EnsureLoaded();
	/** Puts the saved world back; runs once when the world has started play. */
	void RestoreWorld();
	bool ApplyProfile(APlayerController* Player, const FAshfallPlayerProfile& Profile);
	void RestoreActors();
	void OnActorSpawned(AActor* Actor);
	void TryRestore(TWeakObjectPtr<APlayerController> Player, int32 Attempt);
	void OnTearDown(UWorld* InWorld);
	void Tell(const FText& Message) const;

	UPROPERTY(Transient) TObjectPtr<UAshfallSaveGame> Save;
	bool bLoadTried = false;
	/** Players who joined and wait for their profile: until it is applied their body is a fresh one and must not overwrite what the save has. */
	TSet<TWeakObjectPtr<const AController>> WaitingForProfile;
	/** After the group was wiped nothing is written any more (the world is being thrown away). */
	bool bWritesBlocked = false;
	/** Actors with IAshfallSaveable that were spawned during play (the others were placed in the level). */
	TSet<TWeakObjectPtr<AActor>> SpawnedSaveables;
	FDelegateHandle SpawnHandle;
	FTimerHandle AutosaveTimer;
	FDelegateHandle TearDownHandle;
};
