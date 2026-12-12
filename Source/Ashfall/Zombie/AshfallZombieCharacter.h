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

/** What a zombie is doing. The server decides, clients only read it (look and sound). M5a uses Idle, Stagger, Dead; the rest comes with the AI. */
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
 * Body of a zombie: hidden mannequin with the rigid parts from its definition, health (team 1), blood and ragdoll.
 * Server authoritative: health replicates through the health component, state and death through this class.
 * The brain (AAshfallZombieController) arrives in M5b.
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

	// IAshfallStaggerInterface
	virtual void ApplyStagger_Implementation(float Seconds, FVector FromDirection, AActor* Attacker) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallRagdollComponent> Ragdoll;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UAshfallBloodComponent> Blood;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BodyParts;

	UPROPERTY(ReplicatedUsing = OnRep_State) EAshfallZombieState State = EAshfallZombieState::Idle;
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	/** Direction of the killing hit, so every machine throws the ragdoll the same way. Set before bDead. */
	UPROPERTY(Replicated) FVector_NetQuantizeNormal DeathDirection = FVector_NetQuantizeNormal(0.f, 0.f, 1.f);

	UFUNCTION() void OnRep_Definition();
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);

	void BuildBody();
	void ApplyDefinition();
	void ApplyStateSpeed();
	void EndStagger();
	void BeginDeadVisuals();

	FTimerHandle StaggerTimer;
	bool bRagdolling = false;
};
