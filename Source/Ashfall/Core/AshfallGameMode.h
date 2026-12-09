#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AshfallGameMode.generated.h"

class APlayerStart;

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

	/** Server only. Does nothing unless bAllowRespawn is set. The real death/downed flow follows in M4. */
	UFUNCTION(BlueprintCallable, Category = "Ashfall|Respawn")
	void RequestRespawn(AController* Controller);

	UFUNCTION(BlueprintPure, Category = "Ashfall|Respawn")
	bool IsRespawnAllowed() const { return bAllowRespawn; }

protected:
	/** Hardcore default: no respawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Respawn")
	bool bAllowRespawn = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Respawn", meta = (ClampMin = "0", EditCondition = "bAllowRespawn"))
	float RespawnDelaySeconds = 10.f;

	/** A PlayerStart counts as occupied while a pawn stands closer than this (cm, 2D). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Spawn", meta = (ClampMin = "0"))
	float PlayerStartClearRadius = 150.f;

private:
	bool IsStartOccupiedByPawn(const AActor* Start, const AController* Asking) const;
	float DistanceToClosestPawn(const AActor* Start, const AController* Asking) const;

	int32 NextGuestNumber = 1;

	/** Which start each player got, so two players never share one while more starts exist. */
	TMap<TWeakObjectPtr<const AController>, TWeakObjectPtr<AActor>> ClaimedStarts;
};
