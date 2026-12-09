#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AshfallMovementComponent.generated.h"

/**
 * Character movement with a "realistic" body turn: the body does not spin with every mouse move. While standing,
 * the head follows the view (see AAshfallCharacter) and the body only turns when the view is more than
 * BodyTurnThresholdDegrees away, then it turns at TurnInPlaceRate until it faces the view again.
 * While moving the body faces the view (strafe style, the walk animations have all eight directions).
 * Runs inside the normal movement tick (PhysicsRotation) on the server and the owning client, so there is no
 * extra tick and no extra replication: the actor rotation replicates as usual.
 */
UCLASS()
class ASHFALL_API UAshfallMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UAshfallMovementComponent();

	/** Standing still: the body starts turning when the view is further away than this (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashfall|BodyTurn", meta = (ClampMin = "10", ClampMax = "180"))
	float BodyTurnThresholdDegrees = 90.f;

	/** A turn started by the threshold ends when the body is this close to the view (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashfall|BodyTurn", meta = (ClampMin = "0.5", ClampMax = "45"))
	float BodyTurnStopDegrees = 8.f;

	/** Turn speed while standing (degrees per second). Slow on purpose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashfall|BodyTurn", meta = (ClampMin = "10"))
	float TurnInPlaceRate = 160.f;

	/** Turn speed while moving (degrees per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashfall|BodyTurn", meta = (ClampMin = "10"))
	float MovingTurnRate = 360.f;

	/** Below this speed (cm/s) the character counts as standing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashfall|BodyTurn", meta = (ClampMin = "0"))
	float MovingSpeedThreshold = 10.f;

	/** True while a threshold turn is in progress. */
	UFUNCTION(BlueprintPure, Category = "Ashfall|BodyTurn")
	bool IsTurningInPlace() const { return bTurningInPlace; }

protected:
	virtual void PhysicsRotation(float DeltaTime) override;

private:
	bool bTurningInPlace = false;
};
