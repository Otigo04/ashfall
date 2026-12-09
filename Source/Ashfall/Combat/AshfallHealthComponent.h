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

	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnDamaged OnDamaged;
	UPROPERTY(BlueprintAssignable, Category = "Health") FAshfallOnDeath OnDeath;

	UFUNCTION(BlueprintPure, Category = "Health") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Health") float GetHealthShare() const { return Health / FMath::Max(MaxHealth, 1.f); }
	UFUNCTION(BlueprintPure, Category = "Health") bool IsDead() const { return Health <= 0.f; }
	UFUNCTION(BlueprintCallable, Category = "Health") void Heal(float Amount);
	/** Seconds since the last hit; large if never hit. */
	float GetTimeSinceDamage() const { return SinceDamage; }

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

	UPROPERTY(Replicated) float Health = 100.f;
	UPROPERTY(Transient) FAshfallDamageInfo Pending;
	float SinceDamage = 1000.f;
	bool bHasPending = false;
};
