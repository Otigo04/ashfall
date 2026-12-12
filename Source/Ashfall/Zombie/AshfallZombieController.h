#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "AshfallZombieController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Hearing;
class UAshfallZombieDefinition;

/**
 * Brain of a zombie, server only. Hears through the noise API (AIPerception hearing), sees with its own cone check
 * and line trace (so fog and darkness can scale it later), and runs a small state machine from a timer, not a tick:
 * Idle/Wander -> Investigate (a noise) -> Chase (a player seen or very close) -> Search (lost sight) -> Wander.
 * The attack comes in M5c.
 */
UCLASS()
class ASHFALL_API AAshfallZombieController : public AAIController
{
	GENERATED_BODY()

public:
	AAshfallZombieController();

	UFUNCTION(BlueprintPure, Category = "Zombie") AActor* GetTarget() const { return Target.Get(); }

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	UPROPERTY(Transient) TObjectPtr<UAISenseConfig_Hearing> HearingConfig;
	UPROPERTY(Transient) TObjectPtr<const UAshfallZombieDefinition> Definition;

	UFUNCTION() void HandlePerception(AActor* Actor, FAIStimulus Stimulus);

	/** The think timer: senses and decisions, a few times a second. */
	void Think();
	void EnterState(EAshfallZombieState NewState);
	AAshfallZombieCharacter* GetZombie() const { return Cast<AAshfallZombieCharacter>(GetPawn()); }

	// ---- senses
	/** Nearest living, non-allied player that can be seen or is very close, or null. */
	AActor* FindVisiblePlayer() const;
	bool IsValidTarget(const AActor* Candidate) const;

	// ---- states
	void ThinkChase(double Now);
	void ThinkInvestigate(double Now);
	void ThinkSearch(double Now);
	void ThinkWander(double Now);
	void StartChase(AActor* NewTarget);
	void StartInvestigate(const FVector& Where);
	void StartSearch(const FVector& Where);
	void StartWander();
	void GoTo(const FVector& Where, float AcceptRadius);
	void DrawDebug(double Now) const;

	TWeakObjectPtr<AActor> Target;
	FVector Home = FVector::ZeroVector;
	FVector Interest = FVector::ZeroVector;   // noise place or last place the target was seen
	FVector LastMoveGoal = FVector::ZeroVector;
	double StateSince = 0.0;
	double LastSeenTime = 0.0;
	double NextWanderTime = 0.0;
	bool bArrived = false;
	EAshfallZombieState CurrentState = EAshfallZombieState::Idle;
	FTimerHandle ThinkTimer;
};
