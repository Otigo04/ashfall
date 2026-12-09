#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "AshfallShoulderViewComponent.generated.h"

class ACharacter;
class UInputAction;
class UInputMappingContext;
struct FMinimalViewInfo;

/** One camera distance, relative to the pivot above the character, in view space. */
USTRUCT(BlueprintType)
struct FAshfallViewPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View") float Distance = 265.f;
	/** Sideways offset towards the active shoulder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View") float Side = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View") float Height = 30.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAshfallOnViewChanged, int32, ViewIndex, bool, bRightShoulder);

/**
 * Over the shoulder camera with several distances (V cycles) and a shoulder swap (X).
 * It places the camera itself through a camera modifier, so spring arm settings do not matter.
 * Local player only, nothing to replicate.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallShoulderViewComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallShoulderViewComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	/** Cycled in this order: near, medium, far. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Presets") TArray<FAshfallViewPreset> Views;
	/** Used while aiming, whatever view is selected. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Presets") FAshfallViewPreset AimView;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Presets", meta = (ClampMin = "0")) int32 StartView = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Feel") float PivotHeight = 55.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Feel") float BlendSpeed = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Feel") float ProbeRadius = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Input") FKey ViewKey = EKeys::V;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Input") FKey ShoulderKey = EKeys::X;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Input") FKey GamepadViewKey = EKeys::Gamepad_Special_Left;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View|Input") FKey GamepadShoulderKey = EKeys::Gamepad_RightThumbstick;

	UPROPERTY(BlueprintAssignable, Category = "View") FAshfallOnViewChanged OnViewChanged;

	UFUNCTION(BlueprintCallable, Category = "View") void CycleView();
	UFUNCTION(BlueprintCallable, Category = "View") void SetView(int32 Index);
	UFUNCTION(BlueprintCallable, Category = "View") void SwapShoulder();
	UFUNCTION(BlueprintPure, Category = "View") int32 GetViewIndex() const { return ViewIndex; }
	UFUNCTION(BlueprintPure, Category = "View") bool IsRightShoulder() const { return bRightShoulder; }

	void ApplyView(FMinimalViewInfo& View) const;

protected:
	virtual void BeginPlay() override;

private:
	void SetupLocalPlayer();
	float AimAlpha() const;

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Context;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ViewAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ShoulderAction;

	FAshfallViewPreset Current;
	int32 ViewIndex = 0;
	float SideSign = 1.f;
	float CrouchLift = 0.f;
	float LastHalfHeight = 0.f;
	bool bRightShoulder = true;
	bool bLocalReady = false;
};

UCLASS(Transient)
class ASHFALL_API UAshfallViewCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	UAshfallViewCameraModifier();
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

	TWeakObjectPtr<UAshfallShoulderViewComponent> View;
};
