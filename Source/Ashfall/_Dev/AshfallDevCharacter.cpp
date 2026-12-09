#include "_Dev/AshfallDevCharacter.h"
#include "Ashfall.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UObject/ConstructorHelpers.h"

AAshfallDevCharacter::AAshfallDevCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	bUseControllerRotationYaw = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = 450.f;
	GetCharacterMovement()->JumpZVelocity = 420.f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetRootComponent());
	CameraBoom->TargetArmLength = CameraDistance;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);

	// Simple engine primitives so both players are visible to each other (no art needed in M1).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetRootComponent());
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -18.f));
	BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.4f));
	if (CylinderMesh.Succeeded())
	{
		BodyMesh->SetStaticMesh(CylinderMesh.Object);
	}

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(GetRootComponent());
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 67.f));
	HeadMesh->SetRelativeScale3D(FVector(0.3f));
	if (SphereMesh.Succeeded())
	{
		HeadMesh->SetStaticMesh(SphereMesh.Object);
	}
}

void AAshfallDevCharacter::BeginPlay()
{
	Super::BeginPlay();
	UE_LOG(LogAshfall, Log, TEXT("DevCharacter %s BeginPlay: Role=%d NetMode=%d Location=%s"),
		*GetName(), static_cast<int32>(GetLocalRole()), static_cast<int32>(GetNetMode()), *GetActorLocation().ToCompactString());
}

void AAshfallDevCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	const APlayerController* PC = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!IsValid(EnhancedInput) || !InputSubsystem)
	{
		return;
	}

	MoveAction = NewObject<UInputAction>(this, TEXT("DevMove"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = NewObject<UInputAction>(this, TEXT("DevLook"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	JumpAction = NewObject<UInputAction>(this, TEXT("DevJump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	DevMappingContext = NewObject<UInputMappingContext>(this, TEXT("DevMappingContext"));

	auto MapMove = [this](const FKey& Key, EInputAxisSwizzle Swizzle, bool bNegate, bool bUseSwizzle)
	{
		FEnhancedActionKeyMapping& Mapping = DevMappingContext->MapKey(MoveAction, Key);
		if (bUseSwizzle)
		{
			UInputModifierSwizzleAxis* Swz = NewObject<UInputModifierSwizzleAxis>(DevMappingContext);
			Swz->Order = Swizzle;
			Mapping.Modifiers.Add(Swz);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(DevMappingContext));
		}
	};
	MapMove(EKeys::W, EInputAxisSwizzle::YXZ, false, true);
	MapMove(EKeys::S, EInputAxisSwizzle::YXZ, true, true);
	MapMove(EKeys::D, EInputAxisSwizzle::YXZ, false, false);
	MapMove(EKeys::A, EInputAxisSwizzle::YXZ, true, false);

	FEnhancedActionKeyMapping& LookMapping = DevMappingContext->MapKey(LookAction, EKeys::Mouse2D);
	UInputModifierNegate* NegateY = NewObject<UInputModifierNegate>(DevMappingContext);
	NegateY->bX = false;
	NegateY->bY = true;
	NegateY->bZ = false;
	LookMapping.Modifiers.Add(NegateY);

	DevMappingContext->MapKey(JumpAction, EKeys::SpaceBar);

	InputSubsystem->AddMappingContext(DevMappingContext, 0);

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAshfallDevCharacter::Move);
	EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAshfallDevCharacter::Look);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
}

void AAshfallDevCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (DevMappingContext)
				{
					InputSubsystem->RemoveMappingContext(DevMappingContext);
				}
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AAshfallDevCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Axis.X);
}

void AAshfallDevCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}
