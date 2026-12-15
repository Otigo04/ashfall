#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallStaggerInterface.h"
#include "AshfallZombieCharacter.generated.h"

class UAshfallBloodComponent;
class UAshfallRagdollComponent;
class UAshfallZombieDefinition;
class UStaticMeshComponent;

/** What a zombie is doing. The server decides, clients only read it (look and sound). */
UENUM(BlueprintType)
enum class EAshfallZombieState : uint8
{
	Idle,
	Wander,
	Investigate,
	Chase,
	Attack,
	Stagger,
	Search,
	Dead
};

/**
 * Body of a zombie: hidden mannequin (posed by UAshfallZombieAnimInstance) with the rigid parts from its definition,
 * health (team 1), blood and ragdoll.
 * Server authoritative: health replicates through the health component, state, attack, stagger and death through this class.
 * The brain is AAshfallZombieController (server only).
 */
UCLASS()
class ASHFALL_API AAshfallZombieCharacter : public ACharacter, public IAshfallStaggerInterface
{
	GENERATED_BODY()

public:
	AAshfallZombieCharacter();

	/** The kind of zombie. Set on placed actors in the level or right after spawning (replicated once at start). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_Definition, Category = "Zombie") TObjectPtr<UAshfallZombieDefinition> Definition;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;

	UFUNCTION(BlueprintPure, Category = "Zombie") EAshfallZombieState GetZombieState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "Zombie") bool IsZombieDead() const { return bDead; }
	/** Server: the state the AI is in; the movement speed follows from it. Dead and Stagger are set by the body itself. */
	void SetZombieState(EAshfallZombieState NewState);
	/**
	 * Server: puts a new zombie on the floor point Floor and adds it to Into. False if something is in the way.
	 * Used by spawners; placed zombies need nothing.
	 */
	static bool Spawn(UWorld* World, UAshfallZombieDefinition* Definition, const FVector& Floor, float Yaw,
		TArray<TWeakObjectPtr<AAshfallZombieCharacter>>& Into);

	/** The floor point under the body (what Spawn takes). */
	FVector GetFloorPoint() const;
	const UAshfallZombieDefinition* GetDefinition() const { return Definition; }

	/** Server: far from every player. No AI, movement, animation or network updates until it is woken. */
	void SetAsleep(bool bNewAsleep);
	bool IsAsleep() const { return bAsleep; }

	/** Server: show the attack swing on every machine. The damage is the brain's business. */
	void PlayAttack();

	// for the pose, valid on every machine
	/** Seconds since the running swing started, negative if there is none. */
	float GetSwingAge() const;
	/** Seconds since the running stagger started, negative if there is none. */
	float GetStaggerAge() const;
	float GetStaggerSeconds() const { return StaggerSeconds; }
	float GetAttackWindup() const;
	float GetAttackRecover() const;

	// IAshfallStaggerInterface
	virtual void ApplyStagger_Implementation(float Seconds, FVector FromDirection, AActor* Attacker) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallRagdollComponent> Ragdoll;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallBloodComponent> Blood;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BodyParts;

	UPROPERTY(ReplicatedUsing = OnRep_State) EAshfallZombieState State = EAshfallZombieState::Idle;
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	UPROPERTY(ReplicatedUsing = OnRep_Asleep) bool bAsleep = false;
	/** Direction of the killing hit, so every machine throws the ragdoll the same way. Set before bDead. */
	UPROPERTY(Replicated) FVector_NetQuantizeNormal DeathDirection = FVector_NetQuantizeNormal(0.f, 0.f, 1.f);
	// counters, so two swings or staggers in a row are both seen by the clients
	UPROPERTY(ReplicatedUsing = OnRep_Swing) uint8 SwingSerial = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Stagger) uint8 StaggerSerial = 0;
	UPROPERTY(Replicated) float StaggerSeconds = 0.f;

	UFUNCTION() void OnRep_Definition();
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void OnRep_Swing();
	UFUNCTION() void OnRep_Stagger();
	UFUNCTION() void OnRep_Asleep();
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);

	void BuildBody();
	void ApplyDefinition();
	void ApplyStateSpeed();
	void EndStagger();
	void ApplySleep();
	void BeginDeadVisuals();

	FTimerHandle StaggerTimer;
	double SwingStartTime = -1.0;     // local world time, set on every machine
	double StaggerStartTime = -1.0;
	double StaggerImmuneUntil = 0.0;  // server
	bool bRagdolling = false;
};
