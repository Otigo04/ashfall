#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshfallWeaponFX.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USoundBase;

USTRUCT()
struct FAshfallParticle
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material = nullptr;
	UPROPERTY(Transient) TObjectPtr<USoundBase> BounceSound = nullptr;

	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	FVector StartScale = FVector::OneVector;
	FVector EndScale = FVector::OneVector;
	float Gravity = 0.f;
	float Drag = 0.f;
	float Age = 0.f;
	float Life = 1.f;
	float Opacity = 1.f;
	float Roll = 0.f;
	float Rest = 0.5f;           // half height used when lying on the floor
	bool bFaceCamera = false;
	bool bBounce = false;
	bool bAlignToVelocity = false;
	bool bSettled = false;
	bool bTracer = false;
	float Travel = 0.f;          // tracer: remaining distance
};

/** One actor per player that owns all short lived weapon effects (casings, smoke, sparks, tracers, holes). */
UCLASS()
class ASHFALL_API AAshfallWeaponFX : public AActor
{
	GENERATED_BODY()

public:
	AAshfallWeaponFX();
	virtual void Tick(float DeltaSeconds) override;

	void Casing(UStaticMesh* Mesh, const FTransform& At, const FVector& Velocity);
	void Magazine(UStaticMesh* Mesh, const FTransform& At, const FVector& Velocity);
	void Smoke(const FVector& At, const FVector& Velocity, float StartSize, float EndSize, float Life, float Opacity);
	void Tracer(const FVector& From, const FVector& To);
	void Impact(const FHitResult& Hit, bool bDecal);

protected:
	virtual void BeginPlay() override;

private:
	FAshfallParticle& Spawn(UStaticMesh* Mesh, const FTransform& At, UMaterialInterface* Material = nullptr);

	UPROPERTY(Transient) TArray<FAshfallParticle> Particles;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Plane;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> HoleMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> ImpactSounds;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> CasingSounds;
};
