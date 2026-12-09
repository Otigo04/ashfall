#include "Player/AshfallMovementComponent.h"

#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"

UAshfallMovementComponent::UAshfallMovementComponent()
{
	// The body follows the view through PhysicsRotation below, not through the engine's built-in modes.
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bAllowPhysicsRotationDuringAnimRootMotion = false;
}

void UAshfallMovementComponent::PhysicsRotation(float DeltaTime)
{
	if (!HasValidData() || !CharacterOwner->Controller || !UpdatedComponent)
	{
		return;   // simulated proxies receive the rotation through actor replication
	}
	if (HasAnimRootMotion())
	{
		return;
	}

	const FRotator ViewRotation = CharacterOwner->Controller->GetControlRotation();
	FRotator Current = UpdatedComponent->GetComponentRotation();
	const float Delta = FRotator::NormalizeAxis(ViewRotation.Yaw - Current.Yaw);

	const bool bMoving = Velocity.SizeSquared2D() > FMath::Square(MovingSpeedThreshold) || !GetCurrentAcceleration().IsNearlyZero();
	if (bMoving)
	{
		bTurningInPlace = false;
	}
	else if (FMath::Abs(Delta) > BodyTurnThresholdDegrees)
	{
		bTurningInPlace = true;
	}
	else if (FMath::Abs(Delta) < BodyTurnStopDegrees)
	{
		bTurningInPlace = false;
	}

	if (!bMoving && !bTurningInPlace)
	{
		return;
	}

	const float Rate = bMoving ? MovingTurnRate : TurnInPlaceRate;
	const float Step = Rate * DeltaTime;
	Current.Yaw = FRotator::NormalizeAxis(Current.Yaw + FMath::Clamp(Delta, -Step, Step));
	Current.Pitch = 0.f;
	Current.Roll = 0.f;
	MoveUpdatedComponent(FVector::ZeroVector, Current, /*bSweep*/ false);
}
