#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Player/AshfallLifeState.h"
#include "AshfallPlayerState.generated.h"

class AAshfallPlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAshfallOnLifeStateChanged, AAshfallPlayerState*, PlayerState, EAshfallLifeState, NewState);

/**
 * Replicated to everybody: per-player data that others must see. Name and UniqueNetId come from the engine base
 * class and are not stored again. Only the server changes the life state.
 */
UCLASS()
class ASHFALL_API AAshfallPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AAshfallPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Ashfall|Life")
	EAshfallLifeState GetLifeState() const { return LifeState; }

	UFUNCTION(BlueprintPure, Category = "Ashfall|Life")
	bool IsAlive() const { return LifeState == EAshfallLifeState::Alive; }

	/** Server only. */
	UFUNCTION(BlueprintCallable, Category = "Ashfall|Life")
	void SetLifeState(EAshfallLifeState NewState);

	/** Server world time (GetServerWorldTimeSeconds) at which a dead player comes back; 0 = not waiting for a respawn. */
	float GetRespawnEndTime() const { return RespawnEndTime; }
	/** Server only. */
	void SetRespawnEndTime(float ServerTime);

	UPROPERTY(BlueprintAssignable, Category = "Ashfall|Life")
	FAshfallOnLifeStateChanged OnLifeStateChanged;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_LifeState)
	EAshfallLifeState LifeState = EAshfallLifeState::Alive;

	UFUNCTION()
	void OnRep_LifeState(EAshfallLifeState OldState);

	UPROPERTY(Replicated)
	float RespawnEndTime = 0.f;

private:
	/** Shared by the server setter and OnRep so the listen-server host sees its own changes too. */
	void ApplyLifeState(EAshfallLifeState OldState);
};
