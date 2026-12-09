#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AshfallRagdollComponent.generated.h"

/**
 * Turns a character into a ragdoll when its health component reports death. The rigid body parts of the
 * modular character hang on the bones, so they fall with the physics asset of the skeleton mesh.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallRagdollComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallRagdollComponent();

	/** Push of the killing hit, in impulse units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ragdoll") float HitImpulse = 5200.f;
	/** Speed the upper body is thrown with, so the corpse topples instead of folding where it stood. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ragdoll") float KnockSpeed = 330.f;
	/** 0 = the body stays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ragdoll") float CorpseLifeSpan = 0.f;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandleDeath(const FAshfallDamageInfo& Info);
};
