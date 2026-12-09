#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AI/AshfallBarkComponent.h"
#include "Combat/AshfallBodyLanguageInterface.h"
#include "Combat/AshfallHealthComponent.h"
#include "AI/AshfallAIDebugInterface.h"
#include "AI/AshfallAlertableInterface.h"
#include "Perception/AIPerceptionTypes.h"
#include "AshfallEnemyController.generated.h"

class ACharacter;
class UAIPerceptionComponent;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;
class UAshfallBodyLanguageComponent;
class UAshfallEnemyDefinition;
class UAshfallSquadSubsystem;
class UAshfallWeaponComponent;

UENUM(BlueprintType)
enum class EAshfallEnemyState : uint8
{
	Patrol,        // walking the route, chatting, looking around
	Investigate,   // heard something, goes to look
	TakeCover,     // running to a cover spot
	Hide,          // crouched behind cover, reloading if needed
	Peek,          // out of cover, shooting
	Fight,         // no cover found: stands, strafes, shoots
	Search,        // lost the target, checks where it could hide
	Push,          // rushes a target that reloads or is hurt
	Flank,         // goes around to the side of the target
	Suppress,      // keeps shooting so that an ally can move
	Dead
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAshfallOnEnemyState, EAshfallEnemyState, OldState, EAshfallEnemyState, NewState);

/**
 * Brain of an armed enemy: AIPerception (sight, hearing) plus its own health component, a state machine, spatial
 * queries on the navmesh and squad agreements (UAshfallSquadSubsystem). Server only, like every AI controller.
 *  AshfallEnemyController.cpp  senses, events, shooting, debug
 *  AshfallEnemyTactics.cpp     combat: cover, flanking, rushing, searching
 *  AshfallEnemyRoutine.cpp     calm life: patrol, small talk, noises, corpses
 */
UCLASS()
class ASHFALL_API AAshfallEnemyController : public AAIController, public IAshfallAlertableInterface,
	public IAshfallAIDebugInterface
{
	GENERATED_BODY()

public:
	AAshfallEnemyController();

	virtual void Tick(float DeltaSeconds) override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	virtual void AlertToThreat_Implementation(AActor* Threat, FVector Location) override;
	virtual FVector GetClaimedCover_Implementation() const override { return bHasCover ? Cover : FVector::ZeroVector; }
	virtual void NoticeShotNearby_Implementation(AActor* Shooter, FVector Closest) override;
	virtual void NoticeAllyDown_Implementation(AActor* Killer, FVector Location) override;
	virtual void InvestigateNoise_Implementation(FVector Location) override;
	virtual void CoverAlly_Implementation(float Seconds) override;
	virtual bool InviteToChat_Implementation(AActor* Partner, FVector MeetAt) override;

	virtual FAshfallAIDebugInfo GetAIDebugInfo_Implementation() const override;

	UFUNCTION(BlueprintPure, Category = "AI") EAshfallEnemyState GetState() const { return State; }
	UPROPERTY(BlueprintAssignable, Category = "AI") FAshfallOnEnemyState OnStateChanged;
	/** Allies within this distance are warned when this one spots or feels the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI") float AlertRadius = 2500.f;

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	static constexpr float EyeStanding = 160.f;     // above the feet
	static constexpr float ChestCrouched = 95.f;

	// ---- senses, events, shooting (AshfallEnemyController.cpp)
	UFUNCTION() void HandlePerception(AActor* Actor, FAIStimulus Stimulus);
	UFUNCTION() void HandleDamaged(const FAshfallDamageInfo& Info);
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);

	void SetState(EAshfallEnemyState NewState);
	void Engage(AActor* NewTarget, const FVector& Location, bool bWarnAllies);
	void Sense(float DeltaTime);
	void Shoot(float DeltaTime);
	void StopShooting();
	void WarnAllies();
	void ForEachAlly(float Radius, TFunctionRef<void(AController*, APawn*)> Visit) const;
	bool Say(EAshfallBark Bark) const;
	void Signal(EAshfallGesture Gesture, const FVector& Towards, float Seconds = 1.2f) const;
	void LookAt(const FVector& Point, float Seconds) const;

	bool IsHostile(const AActor* Actor) const;
	bool IsCalm() const { return State == EAshfallEnemyState::Patrol || State == EAshfallEnemyState::Investigate; }
	bool IsFighting() const;
	/** True if no level geometry lies between the two points. */
	bool Clear(const FVector& From, const FVector& To) const;
	/** Distance from From to whatever level geometry blocks the way to To, or -1 if nothing does. */
	float BlockedAt(const FVector& From, const FVector& To) const;
	bool FriendInLine(const FVector& To) const;
	void Run(const FVector& Goal, float Speed);
	bool HasArrived(const FVector& Goal, float Radius = 70.f) const;
	void FaceToward(const FVector& Point, float DeltaTime);
	FVector Feet() const;

	// ---- combat (AshfallEnemyTactics.cpp)
	void TickCombat(float DeltaTime);
	/** Reconsiders the plan: fall back, rush or flank. */
	void Think();
	void TickTakeCover();
	void TickHide(float DeltaTime);
	void TickPeek(float DeltaTime);
	void TickFight(float DeltaTime);
	void TickPush();
	void TickFlank();
	void TickSuppress(float DeltaTime);
	void TickSearch(float DeltaTime);
	bool FindCover(float WantedDistance, bool bMustMove);
	/** False if there was nowhere better to go; the enemy then keeps what it has. */
	bool GoToCover(float WantedDistance, bool bMustMove);
	/** Back behind cover after a peek. */
	void Duck();
	/** False if every way out of the cover is being watched by the target. */
	bool ChoosePeek();
	void StartPeek();
	bool StartPush();
	bool StartFlank();
	bool FindFlank(FVector& Out) const;
	void StartSearch();
	void GiveUp();
	bool TargetVulnerable() const;
	/** Is the target's crosshair on this point? */
	bool UnderAim(const FVector& Point) const;

	// ---- calm life (AshfallEnemyRoutine.cpp)
	void TickPatrol(float DeltaTime);
	void TickChat(float DeltaTime);
	void TickInvestigate(float DeltaTime);
	void StartInvestigate(const FVector& Location, bool bSupport);
	void LookForCorpses();
	void EndChat();

	UPROPERTY(Transient) TObjectPtr<UAISenseConfig_Sight> SightConfig;
	UPROPERTY(Transient) TObjectPtr<UAISenseConfig_Hearing> HearingConfig;
	UPROPERTY(Transient) TObjectPtr<ACharacter> Body;
	UPROPERTY(Transient) TObjectPtr<UAshfallWeaponComponent> Weapon;
	UPROPERTY(Transient) TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(Transient) TObjectPtr<UAshfallBarkComponent> Voice;
	UPROPERTY(Transient) TObjectPtr<UAshfallBodyLanguageComponent> Language;
	UPROPERTY(Transient) TObjectPtr<UAshfallSquadSubsystem> Squad;
	UPROPERTY(Transient) TObjectPtr<UAshfallEnemyDefinition> Definition;
	UPROPERTY(Transient) TObjectPtr<AActor> Target;

	EAshfallEnemyState State = EAshfallEnemyState::Patrol;
	float StateTime = 0.f;
	float Reaction = -1.f;       // counts down after spotting the player in a calm state
	float ReactionFull = 1.f;
	float SenseTimer = 0.f;
	float Unseen = 100.f;        // seconds since the target was last visible
	float SeenTime = 0.f;        // how long it has been visible without a break: the aim settles
	bool bSees = false;
	bool bExposed = false;       // the target can see into the cover
	FVector LastKnown = FVector::ZeroVector;
	FVector TargetVelocity = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	FVector Cover = FVector::ZeroVector;
	FVector PeekSpot = FVector::ZeroVector;
	TArray<FVector> Peeks;       // every way to shoot from the current cover
	int32 LastPeek = INDEX_NONE;
	int32 PeekDelays = 0;
	bool bHasCover = false;

	float Suppression = 0.f;     // 0..1, from bullets passing close and hits
	float EngagedTime = 0.f;
	float ThinkTimer = 1.f;
	float RushCooldown = 0.f;
	float SuppressTime = 0.f;
	float AlertedTime = 0.f;     // on edge after a contact
	float StillTime = 0.f;       // how long the target has stayed around Anchor
	FVector Anchor = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;   // of a push or a flank
	bool bRetreated = false;

	TArray<FVector> SearchPoints;
	float SearchTime = 0.f;

	// calm life
	int32 PatrolIndex = 0;
	float Wait = 0.f;
	bool bWalking = false;
	float LookPause = 0.f;       // length of the current stop at a patrol point
	int32 LookStep = 0;
	float LookYaw = 0.f;
	float GlanceTimer = 2.f;
	float NoiseDelay = 0.f;
	bool bSupporting = false;
	bool bCheckedAround = false;
	float ChatTime = -1.f;       // negative: not chatting
	float ChatCooldown = 8.f;
	bool bChatStarter = false;
	int32 ChatTurn = 0;
	FVector ChatSpot = FVector::ZeroVector;
	TWeakObjectPtr<AActor> ChatPartner;
	TSet<TWeakObjectPtr<AActor>> Corpses;
	float CorpseTimer = 0.f;

	float Duration = 1.f;        // how long the current Hide step lasts
	float PeekLength = 2.f;
	float CoverAge = 0.f;        // seconds since the cover was chosen
	float ExposedTime = 0.f;     // how long the target has been able to look behind the cover
	bool bSawInPeek = false;
	int32 BlindPeeks = 0;

	bool bWantsFire = false;
	bool bTrigger = false;
	int32 AmmoAtPull = 0;
	int32 BurstLeft = 0;
	float ShotTimer = 0.f;
	float AimWander = 0.f;
	FVector AimOffset = FVector::ZeroVector;
	float StrafeTimer = 0.f;
	float DodgeCooldown = 0.f;

	// kept for the debug overlay
	float ShareTimer = 0.f;
	TArray<TWeakObjectPtr<AActor>> Told;
	float ToldAt = -1000.f;
	FVector NoiseAt = FVector::ZeroVector;
	float NoiseTime = -1000.f;
};
