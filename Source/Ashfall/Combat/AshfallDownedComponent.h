#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AshfallDownedComponent.generated.h"

class AAshfallCharacter;
class ACharacter;
class APlayerState;
class UBoxComponent;

/**
 * "Down but not out" for a player, server authoritative.
 *
 * A lethal hit puts the player down instead of killing them, as long as a team mate is up (the health component asks
 * ShouldGoDown). A downed player crawls, cannot act and bleeds out after BleedOutSeconds (then they die as usual:
 * death bag, respawn rules of the game mode). A team mate holds the interact key on them for ReviveSeconds; the server
 * counts, aborts when the helper moves away, is hurt or dies, and on success takes one medical item from the helper's
 * bag and stands the player up with ReviveHealthShare of their health.
 *
 * What everybody needs to draw replicates: bIsDowned (OnRep), the bleed-out end time, and the revive end time with the
 * helper. Times are server world times, so every machine computes the remaining seconds itself and nothing ticks.
 * All values live in UAshfallCombatSettings.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallDownedComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallDownedComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsDowned() const { return bIsDowned; }
	/** Seconds until the downed player dies; 0 if not downed. */
	float GetBleedOutRemaining() const;
	/** 0..1 while somebody revives, -1 when nobody does. */
	float GetReviveProgress() const;
	const APlayerState* GetReviver() const { return Reviver; }

	/** Server: a helper starts reviving. False (and a notice for the helper) if it is not allowed. */
	bool ServerBeginRevive(AAshfallCharacter* Helper);
	/** Server: the helper let go of the key. */
	void ServerEndRevive(const AActor* Helper);
	/** Server: the whole group is down, nobody can help. */
	void ServerForceDeath();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool ShouldGoDown(const FAshfallDamageInfo& Info) const;
	bool AnotherPlayerIsUp() const;
	float ServerNow() const;

	UFUNCTION() void HandleDowned(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
	UFUNCTION() void OnRep_Downed();
	void ServerBleedOut();
	void ServerTickRevive();
	void ServerCompleteRevive(AAshfallCharacter* Helper);
	void ServerAbortRevive();
	/** Crawl speed, crouched body, the box a helper aims at: on every machine whenever bIsDowned changes. */
	void ApplyDownedEffects();
	bool TakeMedicalItem(AAshfallCharacter* Helper, bool bConsume) const;

	UPROPERTY(ReplicatedUsing = OnRep_Downed) bool bIsDowned = false;
	UPROPERTY(Replicated) float BleedOutEndTime = 0.f;
	UPROPERTY(Replicated) float ReviveEndTime = 0.f;
	UPROPERTY(Replicated) float ReviveDuration = 0.f;
	UPROPERTY(Replicated) TObjectPtr<APlayerState> Reviver = nullptr;

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(Transient) TObjectPtr<UBoxComponent> ReviveBox;

	// server
	FTimerHandle BleedTimer;
	FTimerHandle ReviveTimer;
	TWeakObjectPtr<AAshfallCharacter> ReviveHelper;
	float ReviveHelperHealthAtStart = 0.f;
	/** Crouch speed before the crawl overrode it (set on first use). */
	float SavedCrouchSpeed = -1.f;
};
