#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AshfallGameMode.generated.h"

class APlayerStart;
class AAshfallPlayerState;
enum class EAshfallLifeState : uint8;

/**
 * Server only (does not exist on clients): spawn and respawn rules.
 * Shared values belong into AAshfallGameState, per-player values into AAshfallPlayerState.
 */
UCLASS()
class ASHFALL_API AAshfallGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAshfallGameMode();

	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/**
	 * Server only. A dead player comes back at a start after UAshfallCombatSettings::RespawnSeconds, without gear
	 * (the death bag stays where they fell). Nothing happens once the whole group is down or dead (game over).
	 * With bAllowRespawn off (the old hardcore switch) nobody comes back.
	 */
	UFUNCTION(BlueprintCallable, Category = "Ashfall|Respawn")
	void RequestRespawn(AController* Controller);

	/** Game over: the host restarts the level (server only). */
	void RestartRun();

	UFUNCTION(BlueprintPure, Category = "Ashfall|Respawn")
	bool IsRespawnAllowed() const { return bAllowRespawn; }

protected:
	/** Decision of M4: a dead player respawns (after RespawnSeconds from the combat settings). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Respawn")
	bool bAllowRespawn = true;

	/** A respawned player's old body stays this long (seconds) next to its death bag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Respawn", meta = (ClampMin = "1"))
	float CorpseLifeSeconds = 600.f;

	/** A PlayerStart counts as occupied while a pawn stands closer than this (cm, 2D). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Spawn", meta = (ClampMin = "0"))
	float PlayerStartClearRadius = 150.f;

private:
	UFUNCTION() void HandleLifeStateChanged(AAshfallPlayerState* PlayerState, EAshfallLifeState NewState);
	void BindPlayerState(APlayerState* PS);
	/** Nobody is up any more: kill the downed, stop all respawns, tell everybody. */
	void CheckGroupWipe();
	/** Dead players watch a living team mate. */
	void UpdateSpectators();
	void RespawnNow(AController* Controller);

	bool IsStartOccupiedByPawn(const AActor* Start, const AController* Asking) const;
	float DistanceToClosestPawn(const AActor* Start, const AController* Asking) const;

	int32 NextGuestNumber = 1;
	TMap<TWeakObjectPtr<AController>, FTimerHandle> RespawnTimers;

	/** Which start each player got, so two players never share one while more starts exist. */
	TMap<TWeakObjectPtr<const AController>, TWeakObjectPtr<AActor>> ClaimedStarts;
};
