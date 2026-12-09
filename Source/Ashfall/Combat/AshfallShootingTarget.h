#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshfallShootingTarget.generated.h"

class UStaticMeshComponent;

/** Steel plate on a stand: swings on every hit, drops after enough damage and stands up again. */
UCLASS()
class ASHFALL_API AAshfallShootingTarget : public AActor
{
	GENERATED_BODY()

public:
	AAshfallShootingTarget();

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual float TakeDamage(float DamageAmount, const struct FDamageEvent& DamageEvent, AController* EventInstigator,
		AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target") float Health = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target") float ResetDelay = 2.5f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target") int32 Hits = 0;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Base;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Post;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Plate;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Ring;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Center;

	float Damage = 0.f;
	float Angle = 0.f;
	float Velocity = 0.f;
	float DownTime = -1.f;
};
