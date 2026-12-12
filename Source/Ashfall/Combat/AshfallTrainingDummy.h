#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallStaggerInterface.h"
#include "AshfallTrainingDummy.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class USceneComponent;

/**
 * M4f test enemy: a stiff dummy that stands where it is placed, hurts the nearest living player who comes
 * within reach (swing with wind-up, damage + Noise.Melee) and stands up again some seconds after it died.
 * It exists to test hits, noise, downed and revive without the zombie AI; M5 replaces it.
 * All logic runs on the server; the clients only see the replicated death flag and swing counter.
 */
UCLASS()
class ASHFALL_API AAshfallTrainingDummy : public AActor, public IAshfallStaggerInterface
{
	GENERATED_BODY()

public:
	AAshfallTrainingDummy();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** False: a plain punching bag that takes hits but never strikes back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Attack") bool bAttacks = true;
	/** Players closer than this (cm, centre to centre) get hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Attack", meta = (ClampMin = "50")) float AttackRangeCm = 220.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Attack", meta = (ClampMin = "0")) float Damage = 25.f;
	/** Pause between two swings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Attack", meta = (ClampMin = "0.2")) float AttackIntervalSeconds = 2.5f;
	/** Time from the start of the swing (and its noise) until the hit lands; a player who steps away in this time is missed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Attack", meta = (ClampMin = "0.05")) float WindupSeconds = 0.6f;
	/** 0 = never gets up again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Health", meta = (ClampMin = "0")) float RespawnSeconds = 8.f;

	UFUNCTION(BlueprintPure, Category = "Dummy") bool IsDummyDead() const { return bDead; }

	// IAshfallStaggerInterface
	virtual void ApplyStagger_Implementation(float Seconds, FVector FromDirection, AActor* Attacker) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Torso;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> ArmPivot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Arm;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAshfallHealthComponent> Health;

	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	/** Counts up with every swing; clients start the swing animation when it changes. */
	UPROPERTY(ReplicatedUsing = OnRep_Swing) uint8 SwingSerial = 0;
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void OnRep_Swing();
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);

	/** Server timer: looks for a victim. */
	void Think();
	void ResolveSwing();
	void Respawn();
	/** Both sides: lay the body down / stand it up and switch collision. */
	void ShowDeadState(bool bNowDead);
	void StartSwingAnimation();

	AActor* FindVictim() const;

	FTimerHandle ThinkTimer;
	FTimerHandle SwingTimer;
	FTimerHandle RespawnTimer;
	TWeakObjectPtr<AActor> SwingTarget;
	double NextAttackTime = 0.0;
	double StaggerUntil = 0.0;
	float SwingAnimTime = -1.f;
};
