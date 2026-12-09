#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AshfallBloodComponent.generated.h"

class UDecalComponent;
class UDamageType;
class USoundBase;

/**
 * Makes the owner bleed when point damage hits it: spray and splatter (AAshfallBloodFX), wounds on the body parts,
 * a flesh hit sound, and a pool once it dies. Also reacts to hits on a corpse.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallBloodComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallBloodComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood", meta = (ClampMin = "0")) float Amount = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") float DripTime = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") float PoolSize = 85.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") int32 MaxWounds = 18;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandlePointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy,
		FVector HitLocation, UPrimitiveComponent* HitComponent, FName BoneName, FVector ShotFromDirection,
		const UDamageType* DamageType, AActor* DamageCauser);
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
	void AddWound(const FVector& Location, const FVector& Direction, bool bBig);

	UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Wounds;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Sounds;
};
