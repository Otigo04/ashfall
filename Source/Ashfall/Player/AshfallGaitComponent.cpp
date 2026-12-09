#include "Player/AshfallGaitComponent.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"

UAshfallGaitComponent::UAshfallGaitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UAshfallGaitComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UAshfallGaitComponent, bWantsRun, COND_SkipOwner);
}

void UAshfallGaitComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetCharacterMovement())
	{
		SetComponentTickEnabled(false);
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	Movement->MaxAcceleration = Acceleration;
	Movement->BrakingDecelerationWalking = BrakingDeceleration;
	Movement->MaxWalkSpeedCrouched = CrouchSpeed;
	ApplySpeed();
}

void UAshfallGaitComponent::BindInput()
{
	APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Character->InputComponent);
	if (!Controller || !Controller->IsLocalController() || !Input)
	{
		return;
	}
	HoldAction = NewObject<UInputAction>(this, TEXT("IA_Run"));
	HoldAction->ValueType = EInputActionValueType::Boolean;
	ToggleAction = NewObject<UInputAction>(this, TEXT("IA_RunToggle"));
	ToggleAction->ValueType = EInputActionValueType::Boolean;

	Context = NewObject<UInputMappingContext>(this);
	Context->MapKey(bToggleRun ? ToggleAction : HoldAction, RunKey);
	Context->MapKey(ToggleAction, GamepadRunKey);

	Input->BindAction(HoldAction, ETriggerEvent::Started, this, &UAshfallGaitComponent::RunPressed);
	Input->BindAction(HoldAction, ETriggerEvent::Completed, this, &UAshfallGaitComponent::RunReleased);
	Input->BindAction(HoldAction, ETriggerEvent::Canceled, this, &UAshfallGaitComponent::RunReleased);
	Input->BindAction(ToggleAction, ETriggerEvent::Started, this, &UAshfallGaitComponent::RunToggled);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(Context, 4);
		bInputBound = true;
	}
}

void UAshfallGaitComponent::RunPressed() { SetWantsRun(true); }
void UAshfallGaitComponent::RunReleased() { SetWantsRun(false); }
void UAshfallGaitComponent::RunToggled() { SetWantsRun(!bWantsRun); }

void UAshfallGaitComponent::SetWantsRun(bool bRun)
{
	if (bWantsRun == bRun)
	{
		return;
	}
	bWantsRun = bRun;
	ApplySpeed();
	if (Character && !Character->HasAuthority())
	{
		ServerSetWantsRun(bRun);
	}
}

void UAshfallGaitComponent::ServerSetWantsRun_Implementation(bool bRun)
{
	bWantsRun = bRun;
	ApplySpeed();
}

float UAshfallGaitComponent::GetTargetSpeed() const
{
	float Speed = bWantsRun ? RunSpeed : WalkSpeed;
	for (const TPair<FName, float>& Limit : Limits)
	{
		Speed = FMath::Min(Speed, Limit.Value);
	}
	return Speed;
}

void UAshfallGaitComponent::SetSpeedLimit_Implementation(FName Source, float MaxSpeed)
{
	Limits.Add(Source, MaxSpeed);
	ApplySpeed();
}

void UAshfallGaitComponent::ClearSpeedLimit_Implementation(FName Source)
{
	if (Limits.Remove(Source) > 0)
	{
		ApplySpeed();
	}
}

void UAshfallGaitComponent::ApplySpeed()
{
	if (!Character)
	{
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	// somebody else changed the speed (block, stun ...): do not fight, wait until our value is back
	if (LastApplied >= 0.f && !FMath::IsNearlyEqual(Movement->MaxWalkSpeed, LastApplied, 0.1f))
	{
		return;
	}
	LastApplied = GetTargetSpeed();
	Movement->MaxWalkSpeed = LastApplied;
}

void UAshfallGaitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Character)
	{
		return;
	}
	if (!bInputBound)
	{
		BindInput();
	}
	ApplySpeed();

	const bool bNow = bWantsRun && !Character->bIsCrouched && Character->GetVelocity().Size2D() > WalkSpeed + 15.f;
	if (bNow != bRunning)
	{
		bRunning = bNow;
		OnRunStateChanged.Broadcast(bRunning);
	}
}
