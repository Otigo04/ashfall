#include "Combat/AshfallBodyLanguageComponent.h"

#include "GameFramework/Actor.h"

UAshfallBodyLanguageComponent::UAshfallBodyLanguageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshfallBodyLanguageComponent::LookAtPoint(FVector Point, float Seconds)
{
	LookPoint = Point;
	LookTime = Seconds;
}

void UAshfallBodyLanguageComponent::PlayGesture(EAshfallGesture Gesture, FVector Towards, float Seconds)
{
	Pose.Gesture = Gesture;
	Pose.GestureTime = 0.f;
	GestureTarget = Towards;
	GestureLeft = Seconds;
}

void UAshfallBodyLanguageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const AActor* Owner = GetOwner();

	float Yaw = 0.f, Pitch = 0.f;
	LookTime -= DeltaTime;
	if (LookTime > 0.f)
	{
		const FRotator To = (LookPoint - (Owner->GetActorLocation() + FVector(0.f, 0.f, 70.f))).Rotation();
		Yaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, To.Yaw), -MaxHeadYaw, MaxHeadYaw);
		Pitch = FMath::Clamp(FRotator::NormalizeAxis(To.Pitch), -MaxHeadPitch, MaxHeadPitch);
	}
	Pose.HeadYaw = FMath::FInterpTo(Pose.HeadYaw, Yaw, DeltaTime, HeadTurnSpeed);
	Pose.HeadPitch = FMath::FInterpTo(Pose.HeadPitch, Pitch, DeltaTime, HeadTurnSpeed);

	GestureLeft -= DeltaTime;
	Pose.GestureTime += DeltaTime;
	Pose.GestureWeight = FMath::FInterpConstantTo(Pose.GestureWeight, GestureLeft > 0.f ? 1.f : 0.f, DeltaTime, 4.f);
	if (Pose.GestureWeight <= 0.f && GestureLeft <= 0.f)
	{
		Pose.Gesture = EAshfallGesture::None;
		return;
	}
	const float To = (GestureTarget - Owner->GetActorLocation()).Rotation().Yaw;
	// the left arm cannot reach far to the right
	Pose.GestureYaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, To), -100.f, 45.f);
}
