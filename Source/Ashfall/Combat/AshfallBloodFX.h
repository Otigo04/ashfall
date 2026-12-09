#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshfallBloodFX.generated.h"

class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;

struct FAshfallDroplet
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Age = 100.f;
	float Size = 1.f;
	bool bAlive = false;
};

USTRUCT()
struct FAshfallMist
{
	GENERATED_BODY()
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material = nullptr;
	FVector Velocity = FVector::ZeroVector;
	float Age = 0.f;
	float Life = 0.4f;
	float StartSize = 8.f;
	float EndSize = 40.f;
	float Roll = 0.f;
};

/** A pool that appears under a body once it lies still, or a wound that keeps dripping. */
USTRUCT()
struct FAshfallBleed
{
	GENERATED_BODY()
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Source = nullptr;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Pool = nullptr;
	FName Bone = NAME_None;
	FVector Offset = FVector::ZeroVector;   // wound position relative to the bone
	float Age = 0.f;
	float Delay = 0.f;
	float Duration = 3.f;
	float Size = 60.f;
	float Next = 0.f;
	bool bPool = false;
};

/**
 * All blood of one world: flying droplets that leave splats where they land, mist at the wound, splatter on
 * the wall behind, dripping wounds and growing pools. Cosmetic only, every client runs its own.
 */
UCLASS(NotBlueprintable, Transient)
class ASHFALL_API AAshfallBloodFX : public AActor
{
	GENERATED_BODY()

public:
	AAshfallBloodFX();
	virtual void Tick(float DeltaSeconds) override;

	/** Finds the blood actor of the world or creates it. */
	static AAshfallBloodFX* Get(UWorld* World);

	/** Amount 1 = a normal bullet wound. */
	void Wound(const FVector& Location, const FVector& Direction, float Amount);
	void Drip(USceneComponent* Source, FName Bone, const FVector& Location, float Duration);
	void Pool(USceneComponent* Source, FName Bone, float Delay, float Size);
	UMaterialInterface* GetWoundMaterial() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") int32 DropletsPerWound = 120;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") int32 MaxDroplets = 700;
	/** Oldest splats are removed beyond this number. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") int32 MaxSplats = 450;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blood") float WallReach = 450.f;

protected:
	virtual void BeginPlay() override;

private:
	void Emit(const FVector& Location, const FVector& Velocity, float Size);
	UDecalComponent* Splat(const FVector& Point, const FVector& Normal, float Size, UMaterialInterface* Material);
	bool TraceWorld(FHitResult& Hit, const FVector& From, const FVector& To) const;
	UMaterialInterface* RandomSplat() const;

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Drops;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Plane;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MistMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PoolMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> SplatMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Splats;
	UPROPERTY(Transient) TArray<FAshfallMist> Mists;
	UPROPERTY(Transient) TArray<FAshfallBleed> Bleeds;
	TArray<FAshfallDroplet> Droplets;
	TArray<FTransform> Transforms;
	int32 NextDroplet = 0;
	bool bDirty = false;
};
