#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallBodyLanguageInterface.h"
#include "AshfallBodyLanguageComponent.generated.h"

/** Head turning and hand signals of a character. Brains call it, the weapon animation reads it. Cosmetic only. */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallBodyLanguageComponent : public UActorComponent, public IAshfallBodyLanguageInterface
{
	GENERATED_BODY()

public:
	UAshfallBodyLanguageComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual FAshfallBodyLanguage GetBodyLanguage_Implementation() const override { return Pose; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body Language") float MaxHeadYaw = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body Language") float MaxHeadPitch = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body Language") float HeadTurnSpeed = 6.f;

	/** Turns the head towards a point in the world for a while. */
	UFUNCTION(BlueprintCallable, Category = "Body Language") void LookAtPoint(FVector Point, float Seconds = 1.5f);
	UFUNCTION(BlueprintCallable, Category = "Body Language") void ClearLook() { LookTime = 0.f; }
	UFUNCTION(BlueprintCallable, Category = "Body Language") void PlayGesture(EAshfallGesture Gesture, FVector Towards, float Seconds = 1.2f);
	UFUNCTION(BlueprintCallable, Category = "Body Language") void StopGesture() { GestureLeft = FMath::Min(GestureLeft, 0.2f); }

private:
	FAshfallBodyLanguage Pose;
	FVector LookPoint = FVector::ZeroVector;
	float LookTime = 0.f;
	float GestureLeft = 0.f;
	FVector GestureTarget = FVector::ZeroVector;
};
