#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AshfallZombieAnimInstance.generated.h"

class UAnimSequence;

/** What the pose depends on, read from the zombie on the game thread every frame. */
struct FAshfallZombieAnimState
{
	float Speed = 0.f;
	float Reach = 0.f;          // how far the arms come forward, 0..1 (follows what the zombie is doing)
	float SwingAge = -1.f;      // seconds since the attack started, negative: not attacking
	float Windup = 0.7f;        // seconds until the hit of the attack lands
	float Recover = 1.f;        // seconds after the hit until the arms are back
	float StaggerAge = -1.f;    // seconds since the stagger started, negative: not staggered
	float StaggerSeconds = 0.f;
};

/**
 * Pose assembled in code: idle / walk / jog by ground speed (play rate follows the speed, so it shuffles when slow),
 * a hunched posture on top, the arms reaching for a victim, the attack swing and the stagger.
 */
struct FAshfallZombieAnimProxy : public FAnimInstanceProxy
{
	FAshfallZombieAnimProxy() = default;
	explicit FAshfallZombieAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void Sample(const UAnimSequence* Sequence, float Time, FCompactPose& Out) const;
	void PoseBody(FCompactPose& Pose) const;

	FAshfallZombieAnimState State;
	const UAnimSequence* Idle = nullptr;   // kept alive by the anim instance
	const UAnimSequence* Walk = nullptr;
	const UAnimSequence* Jog = nullptr;
	float IdleTime = 0.f;
	float Cycle = 0.f;       // 0..1 through one loop of the walk / jog clip
	float MoveAlpha = 0.f;
	float JogAlpha = 0.f;
	float Reach = 0.f;
};

/** Anim instance of every zombie. Runs on every machine from replicated data, needs no animation blueprint. */
UCLASS(Transient, NotBlueprintable)
class ASHFALL_API UAshfallZombieAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UAshfallZombieAnimInstance();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	FAshfallZombieAnimState State;

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> JogClip;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FAshfallZombieAnimProxy(this); }
};
