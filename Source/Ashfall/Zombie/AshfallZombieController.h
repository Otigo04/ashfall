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
 * Idle/Wander -> Investigate (a noise or an alert) -> Chase (a player seen, very close, or one that hurt it)
 * -> Attack (wind-up, hit, recovery) -> Chase; Search when it loses sight, then Wander again.
 * A chasing zombie draws the others nearby to the spot. Downed and dead players are left alone.
 */
UCLASS()
class ASHFALL_API AAshfallZombieController : public AAIController
{
	GENERATED_BODY()

public:
	AAshfallZombieController();

	UFUNCTION(BlueprintPure, Category = "Zombie") AActor* GetTarget() const { return Target.Get(); }

	/** A noise, or another zombie chasing something at Where: go and look unless already busy with a player. */
	void ReceiveAlert(const FVector& Where);
	/** The body goes to sleep or wakes: no thinking and no hearing while asleep, everything on its mind is forgotten. */
	void SetAsleep(bool bNewAsleep);
	/** The body was knocked off balance: the swing is lost, no steering until it is over. */
	void HandleStagger(float Seconds);

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	UPROPERTY(Transient) TObjectPtr<UAISenseConfig_Hearing> HearingConfig;
	UPROPERTY(Transient) TObjectPtr<const UAshfallZombieDefinition> Definition;

	UFUNCTION() void HandlePerception(AActor* Actor, FAIStimulus Stimulus);
	UFUNCTION() void HandleDamaged(const FAshfallDamageInfo& Info);

	/** The think timer: senses and decisions, a few times a second. */
	void Think();
	void StartThinking();
	void EnterState(EAshfallZombieState NewState);
	AAshfallZombieCharacter* GetZombie() const { return Cast<AAshfallZombieCharacter>(GetPawn()); }

	// ---- senses
	/** Nearest living, non-allied player that can be seen or is very close, or null. */
	AActor* FindVisiblePlayer() const;
	/** Inside the view cone with a free line of sight, or very close. */
	bool CanSee(const AActor* Candidate) const;
	/** Nearest living player with a free line of sight, all around: who to turn to when the victim goes down. */
	AActor* FindNearbyPlayer() const;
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
	/** bTrackBlocked: remember whether the way there is cut off (a partial path or none), which makes it beat things down. */
	void GoTo(const FVector& Where, float AcceptRadius, bool bTrackBlocked = true);
	void DrawDebug(double Now) const;

	// ---- attack and group
	void StartAttack();
	void ResolveAttack();
	void EndAttack();
	void CancelAttack();
	/** True if a swing from here would reach Victim: distance, height, angle (degrees to each side) and line of sight. */
	bool IsInReach(const AActor* Victim, float RangeCm, float HalfAngleDeg) const;
	/** The body turns to the victim instead of where it walks, until StopFacing. */
	void FaceTarget(const AActor* Victim, float TurnRateDeg);
	void FaceLocation(const FVector& Where, float TurnRateDeg);
	void StopFacing();
	void AlertOthers();

	// ---- breaching: the way to the goal is cut off by something that can be beaten down
	/** True if it is busy with a breakable thing this think (walking to it, swinging at it). */
	bool ThinkBreach(double Now);
	void StartBreachSwing(const FVector& Contact);
	void EndBreach();

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AActor> BreakTarget;   // the breakable thing it works on, if any
	EAshfallZombieState BreachReturnState = EAshfallZombieState::Chase;   // what it was doing before the swing at it
	double BreachSince = 0.0;
	double NextBreakSearchTime = 0.0;
	bool bGoalBlocked = false;   // the last way it asked for is partial or missing
	bool bBreachSwing = false;   // the running swing is at BreakTarget, not at a player
	FVector Home = FVector::ZeroVector;
	FVector Interest = FVector::ZeroVector;   // noise place or last place the target was seen
	FVector LastMoveGoal = FVector::ZeroVector;
	double StateSince = 0.0;
	double LastSeenTime = 0.0;
	double NextWanderTime = 0.0;
	double NextAttackTime = 0.0;
	double NextAlertTime = 0.0;
	bool bArrived = false;
	bool bSwinging = false;      // wind-up of an attack: the hit is still to come
	bool bResumeMove = false;    // a stagger stopped the walk to a noise or search spot
	float NormalTurnRate = 180.f;
	FTimerHandle AttackTimer;
	EAshfallZombieState CurrentState = EAshfallZombieState::Idle;
	FTimerHandle ThinkTimer;
};
