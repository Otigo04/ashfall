#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Combat/AshfallBodyLanguageInterface.h"
#include "AshfallWeaponAnimInstance.generated.h"

class UAshfallWeaponDefinition;
class UAnimSequence;

/** Written by the weapon component every frame, read by the animation proxy. */
USTRUCT()
struct FAshfallWeaponAnimState
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UAshfallWeaponDefinition> Weapon = nullptr;
	float RaisedAlpha = 0.f;     // weapon brought up into the sights
	float AimPitch = 0.f;        // degrees, control pitch
	float ReloadTime = -1.f;     // negative: not reloading
	float EquipTime = 100.f;
	float Kick = 0.f;            // degrees of visual recoil
	float KickSide = 0.f;        // -1..1, changes with every shot
	FVector2D Flinch = FVector2D::ZeroVector;  // x = pitch back, y = side: reaction to being hit
	float Speed = 0.f;
	float Direction = 0.f;       // movement direction relative to the facing, degrees
	FVector2D Sway = FVector2D::ZeroVector;  // x = yaw, y = pitch the weapon lags behind the view
	FVector MagazineCenter = FVector::ZeroVector;
	float MagazineHalfHeight = 5.f;
	bool bCrouched = false;
	bool bFalling = false;
	UPROPERTY(Transient) FAshfallBodyLanguage Body;

	// kneeling over something on the floor (inventory, searching); used while Weapon is null
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> KneelPose = nullptr;   // legs and hips
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> StandPose = nullptr;   // blended from and back to
	float Kneel = 0.f;           // 0 standing .. 1 down
};

/**
 * Pose is assembled in code:
 *  1. legs and torso from foot synchronised locomotion clips (play rate follows the ground speed),
 *  2. the weapon is placed relative to the chest (hold poses blended by gait, aim, reload, draw, recoil),
 *  3. two bone IK puts both hands onto the weapon, so they can never drift apart,
 *  4. the DefaultSlot montage (dodge roll, hit, death) on top.
 */
USTRUCT()
struct FAshfallWeaponAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FAshfallWeaponAnimProxy() = default;
	explicit FAshfallWeaponAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual void UpdateAnimationNode(const FAnimationUpdateContext& InContext) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void Sample(const UAnimSequence* Sequence, float Time, bool bLoop, FCompactPose& Out) const;
	/** Time inside a clip at which the feet are where the shared gait cycle says they should be. */
	float SyncedTime(const TArray<TObjectPtr<UAnimSequence>>& Set, int32 Index) const;
	float CycleDistance(const TArray<TObjectPtr<UAnimSequence>>& Set, float ClipSpeed) const;
	void SampleDirectional(const TArray<TObjectPtr<UAnimSequence>>& Set, FCompactPose& Out) const;
	void BuildLegs(FCompactPose& Pose) const;
	void PoseArms(FCompactPose& Pose) const;
	/** One knee down, both hands rummaging on the floor, now and then lifting something to look at it. */
	void PoseKneel(FCompactPose& Pose) const;

	FAshfallWeaponAnimState State;
	float Cycle = 0.f;       // gait cycles, one cycle = two steps
	float Clock = 0.f;       // idle clock
	float MoveAlpha = 0.f;
	float JogAlpha = 0.f;
	float RunAlpha = 0.f;
	float CrouchAlpha = 0.f;
	float FallAlpha = 0.f;
	float SmoothDirection = 0.f;
};

UCLASS(Transient, NotBlueprintable)
class ASHFALL_API UAshfallWeaponAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient) FAshfallWeaponAnimState State;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FAshfallWeaponAnimProxy(this); }
};
