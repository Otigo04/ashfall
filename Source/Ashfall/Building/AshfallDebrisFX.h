#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshfallDebrisFX.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

USTRUCT()
struct FAshfallSplinter
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	FVector Scale = FVector::OneVector;
	float Age = 0.f;
	float Life = 3.f;
	float Rest = 1.f;          // half height when it lies on the floor (cm)
	int32 Bounces = 0;
	bool bSettled = false;
};

/**
 * Splinters of broken wood for one world. Cosmetic only: every machine runs its own, nothing here replicates.
 * It ticks only while splinters are in the air or lying about, then goes back to sleep.
 */
UCLASS(NotBlueprintable, Transient)
class ASHFALL_API AAshfallDebrisFX : public AActor
{
	GENERATED_BODY()

public:
	AAshfallDebrisFX();
	virtual void Tick(float DeltaSeconds) override;

	/** The debris actor of the world, created on first use. Null on a dedicated server (nobody to see it). */
	static AAshfallDebrisFX* Get(UWorld* World);

	/** Throws Count splinters from Point, mostly along Normal. */
	void Burst(const FVector& Point, const FVector& Normal, int32 Count, float SizeCm, const FLinearColor& Color);

	/** Splinters alive at the same time; the oldest are dropped beyond it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debris", meta = (ClampMin = "10")) int32 MaxSplinters = 160;
	/** Seconds a splinter lies on the floor before it is gone (min, max). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debris") FVector2D LifeSeconds = FVector2D(3.f, 6.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debris") float GravityCmPerSecond2 = 980.f;
	/** Speed of the splinters when they leave (cm/s, min, max). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debris") FVector2D LaunchSpeedCmPerSecond = FVector2D(150.f, 520.f);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient) TArray<FAshfallSplinter> Splinters;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Material;
};
