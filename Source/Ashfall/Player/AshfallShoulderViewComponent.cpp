#include "Player/AshfallShoulderViewComponent.h"
#include "Player/AshfallAimStateInterface.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

UAshfallShoulderViewComponent::UAshfallShoulderViewComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	Views = { { 170.f, 55.f, 22.f }, { 265.f, 70.f, 30.f }, { 420.f, 80.f, 48.f } };
	AimView = { 125.f, 65.f, 28.f };
}

void UAshfallShoulderViewComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || Views.IsEmpty())
	{
		SetComponentTickEnabled(false);
		return;
	}
	ViewIndex = FMath::Clamp(StartView, 0, Views.Num() - 1);
	Current = Views[ViewIndex];
	LastHalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

void UAshfallShoulderViewComponent::SetupLocalPlayer()
{
	APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Character->InputComponent);
	if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || !Input)
	{
		return;
	}
	ViewAction = NewObject<UInputAction>(this, TEXT("IA_CameraView"));
	ViewAction->ValueType = EInputActionValueType::Boolean;
	ShoulderAction = NewObject<UInputAction>(this, TEXT("IA_CameraShoulder"));
	ShoulderAction->ValueType = EInputActionValueType::Boolean;

	Context = NewObject<UInputMappingContext>(this);
	Context->MapKey(ViewAction, ViewKey);
	Context->MapKey(ViewAction, GamepadViewKey);
	Context->MapKey(ShoulderAction, ShoulderKey);
	Context->MapKey(ShoulderAction, GamepadShoulderKey);
	Input->BindAction(ViewAction, ETriggerEvent::Started, this, &UAshfallShoulderViewComponent::CycleView);
	Input->BindAction(ShoulderAction, ETriggerEvent::Started, this, &UAshfallShoulderViewComponent::SwapShoulder);

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer());
	UAshfallViewCameraModifier* Modifier = Cast<UAshfallViewCameraModifier>(
		Controller->PlayerCameraManager->AddNewCameraModifier(UAshfallViewCameraModifier::StaticClass()));
	if (Subsystem && Modifier)
	{
		Subsystem->AddMappingContext(Context, 6);
		Modifier->View = this;
		bLocalReady = true;
	}
}

void UAshfallShoulderViewComponent::CycleView()
{
	SetView(Views.Num() ? (ViewIndex + 1) % Views.Num() : 0);
}

void UAshfallShoulderViewComponent::SetView(int32 Index)
{
	if (!Views.IsValidIndex(Index) || Index == ViewIndex)
	{
		return;
	}
	ViewIndex = Index;
	OnViewChanged.Broadcast(ViewIndex, bRightShoulder);
}

void UAshfallShoulderViewComponent::SwapShoulder()
{
	bRightShoulder = !bRightShoulder;
	OnViewChanged.Broadcast(ViewIndex, bRightShoulder);
}

float UAshfallShoulderViewComponent::AimAlpha() const
{
	float Alpha = 0.f;
	for (UActorComponent* Component : Character->GetComponentsByInterface(UAshfallAimStateInterface::StaticClass()))
	{
		Alpha = FMath::Max(Alpha, IAshfallAimStateInterface::Execute_GetViewAimAlpha(Component));
	}
	return FMath::SmoothStep(0.f, 1.f, Alpha);
}

void UAshfallShoulderViewComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Character || !Views.IsValidIndex(ViewIndex))
	{
		return;
	}
	if (!bLocalReady)
	{
		SetupLocalPlayer();
	}
	const FAshfallViewPreset& Target = Views[ViewIndex];
	Current.Distance = FMath::FInterpTo(Current.Distance, Target.Distance, DeltaTime, BlendSpeed);
	Current.Side = FMath::FInterpTo(Current.Side, Target.Side, DeltaTime, BlendSpeed);
	Current.Height = FMath::FInterpTo(Current.Height, Target.Height, DeltaTime, BlendSpeed);
	SideSign = FMath::FInterpTo(SideSign, bRightShoulder ? 1.f : -1.f, DeltaTime, BlendSpeed);

	// crouching moves the capsule centre at once; the camera follows softly
	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	CrouchLift = FMath::FInterpTo(CrouchLift + (LastHalfHeight - HalfHeight), 0.f, DeltaTime, BlendSpeed);
	LastHalfHeight = HalfHeight;
}

void UAshfallShoulderViewComponent::ApplyView(FMinimalViewInfo& View) const
{
	if (!Character)
	{
		return;
	}
	const float Aim = AimAlpha();
	const float Distance = FMath::Lerp(Current.Distance, AimView.Distance, Aim);
	const float Side = FMath::Lerp(Current.Side, AimView.Side, Aim) * SideSign;
	const float Height = FMath::Lerp(Current.Height, AimView.Height, Aim);

	const FRotationMatrix Axes(View.Rotation);
	const FVector Pivot = Character->GetActorLocation() + FVector(0.f, 0.f, PivotHeight + CrouchLift);
	FVector Desired = Pivot - Axes.GetUnitAxis(EAxis::X) * Distance + Axes.GetUnitAxis(EAxis::Y) * Side
		+ Axes.GetUnitAxis(EAxis::Z) * Height;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallShoulderView), false, Character);
	if (Character->GetWorld()->SweepSingleByChannel(Hit, Pivot, Desired, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(ProbeRadius), Params))
	{
		Desired = Hit.Location;
	}
	View.Location = Desired;
}

UAshfallViewCameraModifier::UAshfallViewCameraModifier()
{
	Priority = 64;   // places the camera before shakes and zoom of other modifiers
}

bool UAshfallViewCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	const UAshfallShoulderViewComponent* Component = View.Get();
	if (Component && CameraOwner && CameraOwner->GetViewTarget() == Component->GetOwner())
	{
		Component->ApplyView(InOutPOV);
	}
	return false;
}
