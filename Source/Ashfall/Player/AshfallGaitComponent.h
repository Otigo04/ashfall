#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Player/AshfallGaitInterface.h"
#include "InputCoreTypes.h"
#include "AshfallGaitComponent.generated.h"

class ACharacter;
class UInputAction;
class UInputMappingContext;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAshfallOnRunStateChanged, bool, bRunning);

/**
 * Walk by default, run while Shift is held (gamepad: left stick click toggles).
 * Owns CharacterMovement.MaxWalkSpeed. If another system writes that value (for example the block component),
 * the component stays out of the way until the value it set last is restored.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallGaitComponent : public UActorComponent, public IAshfallGaitInterface
{
	GENERATED_BODY()

public:
	UAshfallGaitComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Matches the walk animations (300 cm/s) played at 75 %. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Speed", meta = (ClampMin = "50")) float WalkSpeed = 225.f;
	/** Matches the jog animations (600 cm/s) played at 75 %. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Speed", meta = (ClampMin = "50")) float RunSpeed = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Speed", meta = (ClampMin = "30")) float CrouchSpeed = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Feel") float Acceleration = 1100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Feel") float BrakingDeceleration = 1300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Input") FKey RunKey = EKeys::LeftShift;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Input") FKey GamepadRunKey = EKeys::Gamepad_LeftThumbstick;
	/** If set, the keyboard key toggles instead of having to be held. The gamepad always toggles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait|Input") bool bToggleRun = false;

	UPROPERTY(BlueprintAssignable, Category = "Gait") FAshfallOnRunStateChanged OnRunStateChanged;

	UFUNCTION(BlueprintCallable, Category = "Gait") void SetWantsRun(bool bRun);
	UFUNCTION(BlueprintPure, Category = "Gait") bool WantsRun() const { return bWantsRun; }
	/** True while the character is really moving faster than a walk. */
	UFUNCTION(BlueprintPure, Category = "Gait") bool IsRunning() const { return bRunning; }
	/** The speed this component currently asks for. */
	UFUNCTION(BlueprintPure, Category = "Gait") float GetTargetSpeed() const;

	virtual void SetSpeedLimit_Implementation(FName Source, float MaxSpeed) override;
	virtual void ClearSpeedLimit_Implementation(FName Source) override;
	virtual bool IsRunRequested_Implementation() const override { return bWantsRun; }

protected:
	virtual void BeginPlay() override;

private:
	void BindInput();
	void RunPressed();
	void RunReleased();
	void RunToggled();
	void ApplySpeed();

	UFUNCTION(Server, Reliable) void ServerSetWantsRun(bool bRun);

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Context;
	UPROPERTY(Transient) TObjectPtr<UInputAction> HoldAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ToggleAction;
	UPROPERTY(Replicated) bool bWantsRun = false;

	TMap<FName, float> Limits;
	float LastApplied = -1.f;
	bool bRunning = false;
	bool bInputBound = false;
};
