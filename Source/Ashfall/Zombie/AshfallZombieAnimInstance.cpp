#include "Zombie/AshfallZombieAnimInstance.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Combat/AshfallPoseMath.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// ground speed (cm/s) at which the mannequin clips look right at play rate 1
	constexpr float WalkClipSpeed = 300.f;
	constexpr float JogClipSpeed = 600.f;
	constexpr float MinPlayRate = 0.35f;

	// the strike starts this long before the hit lands and ends this long after it
	constexpr float StrikeLeadSeconds = 0.13f;
	constexpr float StrikeTailSeconds = 0.06f;

	/** A direction given as forward / right / up of the zombie, in component space. */
	FVector Toward(float Forward, float Right, float Up)
	{
		return AshfallPose::MeshFacing().RotateVector(FVector(Forward, Right, Up).GetSafeNormal());
	}

	/** Positive degrees bend forward. */
	void Lean(FCompactPose& Pose, int32 Bone, float Degrees)
	{
		const FVector RightAxis = AshfallPose::MeshFacing().RotateVector(FVector::RightVector);
		AshfallPose::RotateBone(Pose, Bone, FQuat(RightAxis, FMath::DegreesToRadians(Degrees)));
	}

	/** Where one arm should point: upper arm and forearm, as forward / right / up of the right arm. */
	struct FArmShape
	{
		FVector Upper;
		FVector Lower;
	};

	const FArmShape ReachArm{ FVector(1.f, 0.16f, -0.18f), FVector(1.f, 0.02f, 0.06f) };
	const FArmShape RaisedArm{ FVector(0.1f, 0.35f, 1.f), FVector(-0.45f, -0.1f, 0.9f) };
	const FArmShape StruckArm{ FVector(0.85f, 0.1f, -0.45f), FVector(0.9f, -0.15f, -0.55f) };
	const FArmShape FlailArm{ FVector(-0.15f, 1.f, 0.15f), FVector(0.2f, 0.7f, 0.6f) };

	void PoseArm(FCompactPose& Pose, const TCHAR* Side, float Mirror, const FArmShape& Shape, float Alpha, float Drop)
	{
		if (Alpha <= 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Upper = AshfallPose::FindBone(Bones, *FString::Printf(TEXT("upperarm_%s"), Side));
		const int32 Lower = AshfallPose::FindBone(Bones, *FString::Printf(TEXT("lowerarm_%s"), Side));
		const int32 Hand = AshfallPose::FindBone(Bones, *FString::Printf(TEXT("hand_%s"), Side));
		AshfallPose::PointBone(Pose, Upper, Lower, Toward(Shape.Upper.X, Shape.Upper.Y * Mirror, Shape.Upper.Z - Drop), Alpha);
		AshfallPose::PointBone(Pose, Lower, Hand, Toward(Shape.Lower.X, Shape.Lower.Y * Mirror, Shape.Lower.Z - Drop), Alpha);
	}

	/** Both arms; the left one hangs a little lower, a corpse is not symmetric. */
	void PoseBothArms(FCompactPose& Pose, const FArmShape& Shape, float Alpha)
	{
		PoseArm(Pose, TEXT("r"), 1.f, Shape, Alpha, 0.f);
		PoseArm(Pose, TEXT("l"), -1.f, Shape, Alpha, 0.14f);
	}

	float Ease(float Alpha)
	{
		return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Alpha, 0.f, 1.f));
	}
}

// ---------------------------------------------------------------- instance (game thread)

UAshfallZombieAnimInstance::UAshfallZombieAnimInstance()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleFinder(
		TEXT("/Game/Ashfall/Characters/Mannequins/Anims/Unarmed/MM_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkFinder(
		TEXT("/Game/Ashfall/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> JogFinder(
		TEXT("/Game/Ashfall/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd"));
	IdleClip = IdleFinder.Object;
	WalkClip = WalkFinder.Object;
	JogClip = JogFinder.Object;
}

void UAshfallZombieAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	State = FAshfallZombieAnimState();
}

void UAshfallZombieAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const AAshfallZombieCharacter* Zombie = Cast<AAshfallZombieCharacter>(GetOwningActor());
	if (!Zombie)
	{
		return;
	}
	// the velocity, not the acceleration: AI path following sets no acceleration on the server
	State.Speed = Zombie->GetVelocity().Size2D();
	switch (Zombie->GetZombieState())
	{
	case EAshfallZombieState::Chase:
	case EAshfallZombieState::Attack:
		State.Reach = 1.f;
		break;
	case EAshfallZombieState::Investigate:
	case EAshfallZombieState::Search:
		State.Reach = 0.4f;
		break;
	default:
		State.Reach = 0.f;
		break;
	}
	State.SwingAge = Zombie->GetSwingAge();
	State.Windup = Zombie->GetAttackWindup();
	State.Recover = Zombie->GetAttackRecover();
	State.StaggerAge = Zombie->GetStaggerAge();
	State.StaggerSeconds = Zombie->GetStaggerSeconds();
}

// ---------------------------------------------------------------- proxy (animation thread)

void FAshfallZombieAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UAshfallZombieAnimInstance* Instance = CastChecked<UAshfallZombieAnimInstance>(InAnimInstance);
	State = Instance->State;
	Idle = Instance->IdleClip;
	Walk = Instance->WalkClip;
	Jog = Instance->JogClip;
}

void FAshfallZombieAnimProxy::Update(float DeltaSeconds)
{
	IdleTime += DeltaSeconds;
	MoveAlpha = FMath::FInterpTo(MoveAlpha, FMath::Clamp(State.Speed / 60.f, 0.f, 1.f), DeltaSeconds, 8.f);
	JogAlpha = FMath::FInterpTo(JogAlpha, FMath::SmoothStep(230.f, 420.f, State.Speed), DeltaSeconds, 6.f);
	Reach = FMath::FInterpTo(Reach, State.Reach, DeltaSeconds, 4.f);

	const UAnimSequence* Clip = JogAlpha > 0.5f ? Jog : Walk;
	if (Clip && State.Speed > 3.f && Clip->GetPlayLength() > 0.f)
	{
		const float ClipSpeed = FMath::Lerp(WalkClipSpeed, JogClipSpeed, JogAlpha);
		const float Rate = FMath::Max(State.Speed / ClipSpeed, MinPlayRate);
		Cycle = FMath::Frac(Cycle + DeltaSeconds * Rate / Clip->GetPlayLength());
	}
}

void FAshfallZombieAnimProxy::Sample(const UAnimSequence* Sequence, float Time, FCompactPose& Out) const
{
	const FBoneContainer& Bones = GetRequiredBones();
	Out.SetBoneContainer(&Bones);
	Out.ResetToRefPose();
	if (!Sequence)
	{
		return;
	}
	const float Length = Sequence->GetPlayLength();
	if (Length > 0.f)
	{
		Time = FMath::Fmod(Time, Length);
	}
	FBlendedCurve Curve;
	Curve.InitFrom(Bones);
	UE::Anim::FStackAttributeContainer Attributes;
	FAnimationPoseData Data(Out, Curve, Attributes);
	Sequence->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Time), false, {}, true));
	// the capsule moves the zombie; baked root travel must not
	const FCompactPoseBoneIndex Root(0);
	Out[Root] = Bones.GetRefPoseTransform(Root);
}

void FAshfallZombieAnimProxy::PoseBody(FCompactPose& Pose) const
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const int32 LowSpine = AshfallPose::FindBone(Bones, TEXT("spine_02"));
	const int32 HighSpine = AshfallPose::FindBone(Bones, TEXT("spine_04"));
	const int32 Neck = AshfallPose::FindBone(Bones, TEXT("neck_01"));

	// ---- posture: hunched, head crooked
	Lean(Pose, LowSpine, 8.f);
	Lean(Pose, HighSpine, 6.f);
	const FVector ForwardAxis = AshfallPose::MeshFacing().RotateVector(FVector::ForwardVector);
	AshfallPose::RotateBone(Pose, Neck, FQuat(ForwardAxis, FMath::DegreesToRadians(11.f)));

	// ---- arms towards the victim
	if (Reach > 0.001f)
	{
		PoseBothArms(Pose, ReachArm, Reach);
	}

	// ---- attack: raise during the wind-up, slam down around the hit, come back
	if (State.SwingAge >= 0.f && State.SwingAge < State.Windup + State.Recover)
	{
		const float Time = State.SwingAge;
		const float StrikeStart = FMath::Max(State.Windup - StrikeLeadSeconds, 0.01f);
		const float StrikeEnd = State.Windup + StrikeTailSeconds;
		if (Time < StrikeStart)
		{
			const float Alpha = Ease(Time / (StrikeStart * 0.75f));
			PoseBothArms(Pose, RaisedArm, Alpha);
			Lean(Pose, LowSpine, -16.f * Alpha);
		}
		else if (Time < StrikeEnd)
		{
			const float Alpha = Ease((Time - StrikeStart) / (StrikeEnd - StrikeStart));
			const FArmShape Now{ FMath::Lerp(RaisedArm.Upper, StruckArm.Upper, Alpha), FMath::Lerp(RaisedArm.Lower, StruckArm.Lower, Alpha) };
			PoseBothArms(Pose, Now, 1.f);
			Lean(Pose, LowSpine, FMath::Lerp(-16.f, 30.f, Alpha));
		}
		else
		{
			const float Alpha = 1.f - Ease((Time - StrikeEnd) / FMath::Max(State.Windup + State.Recover - StrikeEnd, 0.01f));
			PoseBothArms(Pose, StruckArm, Alpha);
			Lean(Pose, LowSpine, 30.f * Alpha);
		}
	}

	// ---- stagger: thrown back, arms out, then recovering
	if (State.StaggerAge >= 0.f && State.StaggerAge < State.StaggerSeconds)
	{
		const float In = Ease(State.StaggerAge / 0.1f);
		const float Out = 1.f - Ease((State.StaggerAge / State.StaggerSeconds - 0.4f) / 0.6f);
		const float Alpha = In * Out;
		PoseBothArms(Pose, FlailArm, Alpha);
		Lean(Pose, LowSpine, -30.f * Alpha);
		Lean(Pose, HighSpine, -14.f * Alpha);
	}
}

bool FAshfallZombieAnimProxy::Evaluate(FPoseContext& Output)
{
	FCompactPose& Pose = Output.Pose;
	Sample(Idle, IdleTime * 0.6f, Pose);
	if (MoveAlpha > 0.01f && Walk)
	{
		FCompactPose Move;
		Sample(Walk, Cycle * Walk->GetPlayLength(), Move);
		if (JogAlpha > 0.01f && Jog)
		{
			FCompactPose Fast;
			Sample(Jog, Cycle * Jog->GetPlayLength(), Fast);
			AshfallPose::BlendPoses(Move, Fast, JogAlpha);
		}
		AshfallPose::BlendPoses(Pose, Move, MoveAlpha);
	}
	PoseBody(Pose);
	return true;
}
