#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AshfallDevCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

/**
 * TEMPORARY M1 placeholder pawn (third person, replicated movement via ACharacter).
 * Replaced by AAshfallCharacter in M2 - delete this file then (see docs/milestones/M1_Projekt-Setup.md).
 * Input actions and the mapping context are created at runtime so no input assets are needed yet.
 */
UCLASS()
class ASHFALL_API AAshfallDevCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AAshfallDevCharacter();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);

	UPROPERTY(VisibleAnywhere, Category = "Dev")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Dev")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(VisibleAnywhere, Category = "Dev")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Dev")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(EditAnywhere, Category = "Dev|Camera")
	float CameraDistance = 350.f;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> DevMappingContext;
};
