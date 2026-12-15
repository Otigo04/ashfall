#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshfallHealthComponent.generated.h"

class AController;
class UDamageType;

/** Everything a reaction (blood, flinch, AI, HUD) needs to know about one hit. */
USTRUCT(BlueprintType)
struct FAshfallDamageInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Damage") float Amount = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Damage") FVector Location = FVector::ZeroVector;
	/** Direction the hit travelled. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage") FVector Direction = FVector::ForwardVector;
	UPROPERTY(BlueprintReadOnly, Category = "Damage") FName Bone = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Damage") TObjectPtr<AController> Instigator = nullptr;
	UPROPERTY(BlueprintReadOnly, Category = "Damage") TObjectPtr<AActor> Causer = nullptr;
	/** False for damage without a position (fall, debug key): no wounds then. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage") bool bPoint = false;
	UPROPERTY(BlueprintReadOnly, Category = "Damage") bool bHeadshot = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnDamaged, const FAshfallDamageInfo&, Info);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnDeath, const FAshfallDamageInfo&, Info);
/** A lethal hit that put the owner down instead of killing it (players with a team mate up). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnDowned, const FAshfallDamageInfo&, Info);
/** Asked on the server before a lethal hit kills: return true to go down instead. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FAshfallCanGoDown, const FAshfallDamageInfo&);
/** Any change of the health value, on the server when it happens and on clients when the new value arrives. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAshfallOnHealthChanged, float, NewHealth, float, OldHealth);

/**
 * Health of anything that can be hurt. Listens to the engine damage events, so ApplyDamage / ApplyPointDamage
 * from guns, melee Blueprints and debug keys all work. Server authoritative, Health replicates.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallHealthComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "1")) float MaxHealth = 100.f;
	/** Actors of the same team do not hurt each other. 0 = player, 1 = hostile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health") uint8 Team = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health") float HeadshotMultiplier = 2.5f;
	/** 0 = no regeneration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health|Regeneration") float RegenPerSecond = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health|Regeneration") float RegenDelay = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health") bool bInvulnerable = false;
	/** Players: hits from allies do FriendlyFireScale of their damage (Ashfall Combat settings). Everyone else: allies never hurt each other. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health") bool bUsesFriendlyFireRules = false;

	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnDamaged OnDamaged;
	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnDeath OnDeath;
	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnDowned OnDowned;
	/** Set by whoever manages downing (the downed component); unbound = every lethal hit kills. Server only. */
	FAshfallCanGoDown CanGoDown;
	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnHealthChanged OnHealthChanged;

	UFUNCTION(BlueprintPure, Category = "Health") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Health") float GetHealthShare() const { return Health / FMath::Max(MaxHealth, 1.f); }
	UFUNCTION(BlueprintPure, Category = "Health") bool IsDead() const { return Health <= 0.f; }
	/** Down but not out: health is above 0, nothing can hurt it, it cannot act. Replicated. */
	UFUNCTION(BlueprintPure, Category = "Health") bool IsDowned() const { return bDowned; }
	/** Server only: the end of a downed player. */
	void Kill();
	/** Server only: a downed player gets up with this share of the maximum health. */
	void Revive(float HealthShare);
	/** Server only: back to full health, also from dead. For non-player actors that stand up again (the training dummy); players respawn as new bodies. */
	void ResetToFull();
	/** Server only. */
	UFUNCTION(BlueprintCallable, Category = "Health") void Heal(float Amount);
	/** Server only (loading a save): sets the health directly, without damage reactions. A living body stays at 1 or more. */
	void RestoreHealth(float NewHealth);
	/** Server only. Changes the regeneration at run time and wakes the (otherwise sleeping) regeneration tick. */
	void SetRegen(float PerSecond, float Delay);
	/** Seconds since the last hit; large if never hit. Also right on clients (they see the health drop). */
	float GetTimeSinceDamage() const;

	/** True if both actors have health and share a team. */
	static bool AreAllies(const AActor* A, const AActor* B);
	static bool IsAliveActor(const AActor* Actor);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandlePointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy,
		FVector HitLocation, UPrimitiveComponent* HitComponent, FName BoneName, FVector ShotFromDirection,
		const UDamageType* DamageType, AActor* DamageCauser);
	UFUNCTION() void HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
		AController* InstigatedBy, AActor* DamageCauser);

	UPROPERTY(ReplicatedUsing = OnRep_Health) float Health = 100.f;
	UPROPERTY(Replicated) bool bDowned = false;
	UFUNCTION() void OnRep_Health(float OldHealth);
	/** Single place that changes the value on the server and tells the listeners. */
	void ApplyHealth(float NewHealth);
	void NoteDamageTime();

	UPROPERTY(Transient) FAshfallDamageInfo Pending;
	static constexpr double NeverHit = -1000.0;
	double LastDamageTime = NeverHit;   // world time in seconds
	bool bHasPending = false;
};
