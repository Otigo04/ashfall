#include "Combat/AshfallWeaponAnimInstance.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "TwoBoneIK.h"

namespace
{
	const FName SlotName(TEXT("DefaultSlot"));
	const FName LeftFootMarker(TEXT("L"));
	/** Centre of the closed fist in hand_l bone space (socket HandGrip_L). Fingers +X, palm -Y. */
	const FVector LeftFist(7.521f, -2.529f, 0.f);
	/** The mesh faces +Y in component space; this turns "X forward, Y right" into component space. */
	const FQuat Facing(FVector::UpVector, UE_HALF_PI);

	int32 FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		if (MeshIndex == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)).GetInt();
	}

	FTransform BoneInComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Result = FTransform::Identity;
		while (Bone.GetInt() != INDEX_NONE)
		{
			Result = Result * Pose[Bone];
			Bone = Pose.GetParentBoneIndex(Bone);
		}
		return Result;
	}

	/** Rotates a bone (and its children) by a rotation given in component space. */
	void RotateBone(FCompactPose& Pose, int32 Bone, const FQuat& Delta)
	{
		if (Bone == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex Index(Bone);
		const FQuat Parent = BoneInComponent(Pose, Pose.GetParentBoneIndex(Index)).GetRotation();
		FTransform& Local = Pose[Index];
		FQuat NewRotation = Parent.Inverse() * Delta * Parent * Local.GetRotation();
		NewRotation.Normalize();
		Local.SetRotation(NewRotation);
	}

	FTransform Mix(const FTransform& A, const FTransform& B, float Alpha)
	{
		FTransform Result;
		Result.Blend(A, B, FMath::Clamp(Alpha, 0.f, 1.f));
		Result.NormalizeRotation();
		return Result;
	}

	void BlendPoses(FCompactPose& Base, const FCompactPose& Other, float Alpha)
	{
		if (Alpha <= KINDA_SMALL_NUMBER)
		{
			return;
		}
		for (const FCompactPoseBoneIndex Index : Base.ForEachBoneIndex())
		{
			Base[Index] = Mix(Base[Index], Other[Index], Alpha);
		}
	}

	/**
	 * Replaces the spine_01 subtree with the one of Upper. spine_01 keeps its orientation in component space,
	 * so the aim stays level while the hips lean and twist with the legs.
	 */
	void LayerUpperBody(FCompactPose& Base, const FCompactPose& Upper, int32 Spine, float Alpha)
	{
		if (Alpha <= KINDA_SMALL_NUMBER || Spine == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex SpineIndex(Spine);
		const FQuat UpperSpine = BoneInComponent(Upper, SpineIndex).GetRotation();

		TBitArray<> InUpper(false, Base.GetNumBones());
		InUpper[Spine] = true;
		for (const FCompactPoseBoneIndex Index : Base.ForEachBoneIndex())
		{
			const FCompactPoseBoneIndex Parent = Base.GetParentBoneIndex(Index);
			if (Parent.GetInt() != INDEX_NONE && InUpper[Parent.GetInt()])
			{
				InUpper[Index.GetInt()] = true;
			}
		}

		const FQuat ParentRotation = BoneInComponent(Base, Base.GetParentBoneIndex(SpineIndex)).GetRotation();
		FQuat TargetLocal = ParentRotation.Inverse() * UpperSpine;
		TargetLocal.Normalize();

		for (const FCompactPoseBoneIndex Index : Base.ForEachBoneIndex())
		{
			if (!InUpper[Index.GetInt()])
			{
				continue;
			}
			FTransform Target = Upper[Index];
			if (Index == SpineIndex)
			{
				Target.SetRotation(TargetLocal);
			}
			Base[Index] = Mix(Base[Index], Target, Alpha);
		}
	}

	/**
	 * Moves hand (upper arm and forearm follow) towards a component space target. Alpha 0 keeps the
	 * animated arm, so the weapon can be taken over smoothly.
	 */
	void SolveArm(FCompactPose& Pose, int32 UpperBone, int32 LowerBone, int32 HandBone, const FTransform& Target,
		const FVector& PoleOffset, float Alpha)
	{
		if (Alpha <= 0.001f || UpperBone == INDEX_NONE || LowerBone == INDEX_NONE || HandBone == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex UpperIndex(UpperBone), LowerIndex(LowerBone), HandIndex(HandBone);
		const FTransform Parent = BoneInComponent(Pose, Pose.GetParentBoneIndex(UpperIndex));
		FTransform Upper = Pose[UpperIndex] * Parent;
		FTransform Lower = Pose[LowerIndex] * Upper;
		FTransform Hand = Pose[HandIndex] * Lower;

		const FTransform Wanted = Mix(Hand, Target, Alpha);
		const FVector Pole = FMath::Lerp(Lower.GetLocation(), Upper.GetLocation() + Facing.RotateVector(PoleOffset),
			static_cast<double>(FMath::Min(Alpha, 1.f)));
		AnimationCore::SolveTwoBoneIK(Upper, Lower, Hand, Pole, Wanted.GetLocation(), false, 1.0, 1.0);

		// the forearm follows most of the wrist rotation around its own axis, so sleeve and glove stay joined
		const FVector Axis = (Hand.GetLocation() - Lower.GetLocation()).GetSafeNormal();
		const FQuat Neutral = Lower.GetRotation() * Pose.GetRefPose(HandIndex).GetRotation();
		FQuat Swing, Twist;
		(Wanted.GetRotation() * Neutral.Inverse()).ToSwingTwist(Axis, Swing, Twist);
		Lower.SetRotation(FQuat::Slerp(FQuat::Identity, Twist, 0.85f * FMath::Min(Alpha, 1.f)) * Lower.GetRotation());

		Pose[UpperIndex] = Upper.GetRelativeTransform(Parent);
		Pose[LowerIndex] = Lower.GetRelativeTransform(Upper);
		Hand.SetRotation(Wanted.GetRotation());
		Pose[HandIndex] = Hand.GetRelativeTransform(Lower);
		Pose[UpperIndex].NormalizeRotation();
		Pose[LowerIndex].NormalizeRotation();
		Pose[HandIndex].NormalizeRotation();
	}

	/** Transform of the left hand bone when the fist closes around Point (any space). */
	FTransform LeftHandAt(const FVector& Point, const FVector& Fingers, const FVector& Palm)
	{
		const FQuat Rotation = FRotationMatrix::MakeFromXY(Fingers.GetSafeNormal(), -Palm.GetSafeNormal()).ToQuat();
		return FTransform(Rotation, Point - Rotation.RotateVector(LeftFist));
	}

	struct FHandKey
	{
		float Time;
		FTransform Hand;
		bool bStop;   // the hand rests here for a moment (grab, seat, pull)
	};

	/** Smooth path through the keys: the hand only slows down where it grabs something. */
	FTransform AlongKeys(TConstArrayView<FHandKey> Keys, float Time)
	{
		if (Time <= Keys[0].Time)
		{
			return Keys[0].Hand;
		}
		for (int32 i = 1; i < Keys.Num(); ++i)
		{
			if (Time > Keys[i].Time)
			{
				continue;
			}
			const FHandKey& A = Keys[i - 1];
			const FHandKey& B = Keys[i];
			const float Span = FMath::Max(B.Time - A.Time, 0.001f);
			const float Alpha = (Time - A.Time) / Span;
			auto Velocity = [&Keys](int32 k)
			{
				if (Keys[k].bStop || k == 0 || k == Keys.Num() - 1)
				{
					return FVector::ZeroVector;
				}
				return (Keys[k + 1].Hand.GetLocation() - Keys[k - 1].Hand.GetLocation())
					/ FMath::Max(Keys[k + 1].Time - Keys[k - 1].Time, 0.001f);
			};
			const FVector Location = FMath::CubicInterp(A.Hand.GetLocation(), Velocity(i - 1) * Span,
				B.Hand.GetLocation(), Velocity(i) * Span, Alpha);
			return FTransform(FQuat::Slerp(A.Hand.GetRotation(), B.Hand.GetRotation(),
				FMath::SmoothStep(0.f, 1.f, Alpha)), Location);
		}
		return Keys.Last().Hand;
	}
}

void FAshfallWeaponAnimProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);
	RegisterSlotNodeWithAnimInstance(SlotName);
}

void FAshfallWeaponAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	State = CastChecked<UAshfallWeaponAnimInstance>(InAnimInstance)->State;
}

float FAshfallWeaponAnimProxy::CycleDistance(const TArray<TObjectPtr<UAnimSequence>>& Set, float ClipSpeed) const
{
	const UAnimSequence* Forward = Set.Num() ? Set[0].Get() : nullptr;
	if (!Forward)
	{
		return ClipSpeed;
	}
	const int32 Cycles = FMath::Max(1, Forward->AuthoredSyncMarkers.Num() / 2);
	return ClipSpeed * Forward->GetPlayLength() / Cycles;
}

void FAshfallWeaponAnimProxy::Update(float DeltaSeconds)
{
	const UAshfallWeaponDefinition* Weapon = State.Weapon;
	Clock += DeltaSeconds;
	const float Gait = FMath::SmoothStep(250.f, 420.f, State.Speed);
	MoveAlpha = FMath::FInterpTo(MoveAlpha, FMath::Clamp(State.Speed / 150.f, 0.f, 1.f), DeltaSeconds, 10.f);
	JogAlpha = FMath::FInterpTo(JogAlpha, Gait, DeltaSeconds, 8.f);
	RunAlpha = FMath::FInterpTo(RunAlpha, Gait, DeltaSeconds, 6.f);
	CrouchAlpha = FMath::FInterpTo(CrouchAlpha, State.bCrouched ? 1.f : 0.f, DeltaSeconds, 10.f);
	FallAlpha = FMath::FInterpTo(FallAlpha, State.bFalling ? 1.f : 0.f, DeltaSeconds, 10.f);
	if (State.Speed > 10.f)
	{
		SmoothDirection += FMath::FindDeltaAngleDegrees(SmoothDirection, State.Direction)
			* FMath::Min(1.f, DeltaSeconds * 10.f);
		SmoothDirection = FRotator::NormalizeAxis(SmoothDirection);
	}
	if (!Weapon || State.Speed <= 10.f)
	{
		return;
	}

	// the cycle advances by the distance walked, so the feet stay on the ground at every speed
	const float WalkDistance = FMath::Lerp(CycleDistance(Weapon->RelaxedWalk, Weapon->WalkClipSpeed),
		CycleDistance(Weapon->Walk, Weapon->WalkClipSpeed), State.RaisedAlpha);
	const float Distance = State.bCrouched && Weapon->CrouchWalk
		? Weapon->CrouchClipSpeed * Weapon->CrouchWalk->GetPlayLength()
		: FMath::Lerp(WalkDistance, CycleDistance(Weapon->RelaxedJog, Weapon->JogClipSpeed), JogAlpha);
	const float CyclesPerSecond = FMath::Clamp(State.Speed / FMath::Max(Distance, 1.f), 0.f, 1.8f);
	// clips hold one to four cycles each, 12 is a whole number of all of them
	Cycle = FMath::Fmod(Cycle + DeltaSeconds * CyclesPerSecond, 12.f);
}

void FAshfallWeaponAnimProxy::UpdateAnimationNode(const FAnimationUpdateContext& InContext)
{
	float SlotWeight = 0.f, SourceWeight = 0.f, TotalWeight = 0.f;
	GetSlotWeight(SlotName, SlotWeight, SourceWeight, TotalWeight);
	UpdateSlotNodeWeight(SlotName, SlotWeight, InContext.GetFinalBlendWeight());
}

void FAshfallWeaponAnimProxy::Sample(const UAnimSequence* Sequence, float Time, bool bLoop, FCompactPose& Out) const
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
		Time = bLoop ? FMath::Fmod(Time, Length) : FMath::Clamp(Time, 0.f, Length);
	}
	FBlendedCurve Curve;
	Curve.InitFrom(Bones);
	UE::Anim::FStackAttributeContainer Attributes;
	FAnimationPoseData Data(Out, Curve, Attributes);
	Sequence->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Time), false, {}, bLoop));
	// the capsule moves the character; baked root travel must not
	const FCompactPoseBoneIndex Root(0);
	Out[Root] = Bones.GetRefPoseTransform(Root);
}

float FAshfallWeaponAnimProxy::SyncedTime(const TArray<TObjectPtr<UAnimSequence>>& Set, int32 Index) const
{
	const UAnimSequence* Sequence = Set[Index];
	if (!Sequence)
	{
		return 0.f;
	}
	const float Length = Sequence->GetPlayLength();
	const TArray<FAnimSyncMarker>* Markers = &Sequence->AuthoredSyncMarkers;
	if (Markers->Num() < 2)
	{
		// some diagonals ship without markers but are cut like their forward / backward clip
		const UAnimSequence* Reference = Set[(Index >= 3 && Index <= 5) ? 4 : 0];
		if (Reference && FMath::IsNearlyEqual(Reference->GetPlayLength(), Length, 0.05f))
		{
			Markers = &Reference->AuthoredSyncMarkers;
		}
	}
	const int32 Count = Markers->Num();
	if (Count < 2)
	{
		return FMath::Frac(Cycle) * Length;
	}
	const int32 First = (*Markers)[0].MarkerName == LeftFootMarker ? 0 : 1;
	const float Steps = FMath::Fmod(Cycle * 2.f, static_cast<float>(Count));
	const int32 Step = FMath::FloorToInt32(Steps);
	const int32 From = (First + Step) % Count;
	const float Start = (*Markers)[From].Time;
	float End = (*Markers)[(From + 1) % Count].Time;
	if (End <= Start)
	{
		End += Length;
	}
	return FMath::Fmod(Start + (Steps - Step) * (End - Start), Length);
}

void FAshfallWeaponAnimProxy::SampleDirectional(const TArray<TObjectPtr<UAnimSequence>>& Set, FCompactPose& Out) const
{
	if (Set.Num() < 8)
	{
		Sample(Set.Num() ? Set[0].Get() : nullptr, Clock, true, Out);
		return;
	}
	const float Angle = FMath::Fmod(SmoothDirection + 360.f, 360.f) / 45.f;
	const int32 First = FMath::FloorToInt32(Angle) % 8;
	const int32 Second = (First + 1) % 8;
	const float Alpha = FMath::Frac(Angle);

	Sample(Set[First], SyncedTime(Set, First), true, Out);
	if (Alpha > 0.01f)
	{
		FCompactPose Other;
		Sample(Set[Second], SyncedTime(Set, Second), true, Other);
		BlendPoses(Out, Other, Alpha);
	}
}

void FAshfallWeaponAnimProxy::BuildLegs(FCompactPose& Pose) const
{
	const UAshfallWeaponDefinition* Weapon = State.Weapon;
	const float Raised = FMath::SmoothStep(0.f, 1.f, State.RaisedAlpha);

	Sample(Weapon->CharRelaxedIdle, Clock, true, Pose);
	if (Raised > 0.01f)
	{
		FCompactPose AimStand;
		Sample(Weapon->CharAimIdle, Clock, true, AimStand);
		BlendPoses(Pose, AimStand, Raised);
	}
	if (MoveAlpha > 0.01f)
	{
		FCompactPose Move, Other;
		SampleDirectional(Weapon->RelaxedWalk, Move);
		if (Raised > 0.01f)
		{
			SampleDirectional(Weapon->Walk, Other);
			BlendPoses(Move, Other, Raised);
		}
		if (JogAlpha > 0.01f)
		{
			SampleDirectional(Weapon->RelaxedJog, Other);
			BlendPoses(Move, Other, JogAlpha);
		}
		BlendPoses(Pose, Move, MoveAlpha);
	}
	if (CrouchAlpha > 0.01f && Weapon->CrouchIdle)
	{
		FCompactPose Crouch;
		Sample(Weapon->CrouchIdle, Clock, true, Crouch);
		if (MoveAlpha > 0.01f && Weapon->CrouchWalk)
		{
			FCompactPose CrouchMove;
			Sample(Weapon->CrouchWalk, FMath::Frac(Cycle) * Weapon->CrouchWalk->GetPlayLength(), true, CrouchMove);
			BlendPoses(Crouch, CrouchMove, MoveAlpha);
		}
		BlendPoses(Pose, Crouch, CrouchAlpha);
	}
	if (FallAlpha > 0.01f && Weapon->Fall)
	{
		FCompactPose Falling;
		Sample(Weapon->Fall, Clock, true, Falling);
		BlendPoses(Pose, Falling, FallAlpha);
	}

	if (Raised > 0.01f)
	{
		FCompactPose Upper;
		Sample(Weapon->CharAimIdle, Clock, true, Upper);
		LayerUpperBody(Pose, Upper, FindBone(GetRequiredBones(), TEXT("spine_01")), Raised);
	}
}

void FAshfallWeaponAnimProxy::PoseArms(FCompactPose& Pose) const
{
	const UAshfallWeaponDefinition& Weapon = *State.Weapon;
	const FBoneContainer& Bones = GetRequiredBones();
	const int32 Neck = FindBone(Bones, TEXT("neck_01"));
	if (Neck == INDEX_NONE)
	{
		return;
	}
	const bool bRifle = Weapon.Stance == EAshfallWeaponStance::Rifle;
	const float Raised = FMath::SmoothStep(0.f, 1.f, State.RaisedAlpha);
	const float Reload = Weapon.ReloadWeight(State.ReloadTime);
	const float Draw = 1.f - FMath::SmoothStep(0.f, 0.45f, State.EquipTime);
	const FVector Anchor = BoneInComponent(Pose, FCompactPoseBoneIndex(Neck)).GetLocation();

	// ---- where is the weapon (relative to the chest, X forward)
	// a pistol has no pose of its own when it is down: the arm just swings (IK weight 0)
	FTransform Hold = bRifle
		? Mix(Mix(Weapon.RelaxedPose, Weapon.RunPose, RunAlpha), Weapon.AimPose, Raised)
		: Weapon.AimPose;
	if (!bRifle)
	{
		// raise past the chest and then push out, instead of swinging a straight arm up
		Hold.AddToTranslation(FVector(-18.f, 0.f, -10.f) * (1.f - Raised));
	}
	Hold = Mix(Hold, Weapon.ReloadPose, Reload);
	Hold = Mix(Hold, Weapon.DrawPose, Draw);
	FVector Jolt, Tilt;
	Weapon.SampleReloadMotion(State.ReloadTime, Jolt, Tilt);
	Hold.AddToTranslation(Jolt);
	Hold.SetRotation(Hold.GetRotation() * FRotator(Tilt.X, Tilt.Y, Tilt.Z).Quaternion());

	const FQuat Pitch(FVector::ForwardVector,
		FMath::DegreesToRadians(FMath::Clamp(State.AimPitch, -70.f, 70.f) * Raised));
	FVector Location = Anchor + Pitch.RotateVector(Facing.RotateVector(Hold.GetLocation()));
	Location.Z += FMath::Sin(Clock * 1.7f) * 0.25f * (1.f - MoveAlpha);   // breathing

	// weapon local: sway, recoil
	const float Kick = State.Kick;
	const float SwayScale = FMath::Lerp(1.f, 0.35f, Raised);
	FQuat Local = Hold.GetRotation()
		* FRotator(State.Sway.Y * SwayScale, State.Sway.X * SwayScale, State.Sway.X * SwayScale).Quaternion()
		* FRotator(Kick * Weapon.KickClimb, State.KickSide * Kick * 0.2f, State.KickSide * Kick * 0.4f).Quaternion();
	FQuat Rotation = Pitch * Facing * Local;
	Rotation.Normalize();
	Location -= Rotation.GetForwardVector() * Kick * Weapon.KickBack;
	const FTransform Gun(Rotation, Location);

	// ---- right hand holds the grip
	const FTransform Attach(FRotationMatrix::MakeFromXZ(Weapon.AttachForward, Weapon.AttachUp).ToQuat(),
		Weapon.AttachLocation);
	const float RightAlpha = bRifle ? 1.f : FMath::Max3(Raised, Reload, Draw);
	SolveArm(Pose, FindBone(Bones, TEXT("upperarm_r")), FindBone(Bones, TEXT("lowerarm_r")),
		FindBone(Bones, TEXT("hand_r")), Attach.Inverse() * Gun, FVector(-8.f, 28.f, -30.f), RightAlpha);

	// ---- left hand: support grip, or the reload choreography. All keys are in weapon space.
	FTransform Left = Weapon.SupportHand;
	if (State.ReloadTime >= 0.f)
	{
		const FTransform Support = Weapon.SupportHand;
		auto Offset = [](FTransform Hand, const FVector& By)
		{
			Hand.AddToTranslation(By);
			return Hand;
		};
		auto Magazine = [&](const FVector& By) { return Offset(Weapon.MagHand, By); };
		auto Charge = [&](float Back, float Near, float Up)
		{
			return Offset(Weapon.ChargeHand, FVector(-Back, -Near, Up));
		};
		const FTransform Belt = LeftHandAt(Anchor + Facing.RotateVector(Weapon.BeltPoint),
			Facing.RotateVector(FVector(0.5f, 0.2f, -0.85f)), Facing.RotateVector(FVector(0.f, 1.f, 0.f)))
			.GetRelativeTransform(Gun);

		TArray<FHandKey, TInlineAllocator<16>> Keys;
		Keys.Add({ 0.05f, Support, true });
		if (Weapon.bHandPullsMagazine)
		{
			Keys.Add({ Weapon.MagOutTime, Magazine(FVector::ZeroVector), true });
			Keys.Add({ FMath::Lerp(Weapon.MagOutTime, Weapon.MagDropTime, 0.55f), Magazine(Weapon.MagDropOffset * 0.35f), false });
			Keys.Add({ Weapon.MagDropTime, Magazine(Weapon.MagDropOffset), false });
		}
		else
		{
			// the old magazine drops free, the hand is already on its way to the belt
			Keys.Add({ Weapon.MagOutTime + 0.06f, Offset(Support, FVector(-3.f, -6.f, -6.f)), false });
		}
		Keys.Add({ Weapon.MagInHandTime, Belt, true });
		Keys.Add({ Weapon.MagHandoverTime, Magazine(Weapon.MagHandoverOffset), false });
		Keys.Add({ Weapon.MagSeatTime + 0.02f, Magazine(FVector::ZeroVector), true });
		const float Held = Weapon.MagSeatTime + 0.06f;
		Keys.Add({ Held, Magazine(FVector::ZeroVector), true });
		const float Reach = FMath::Max(Weapon.ChargeStartTime - 0.07f, Held + 0.04f);
		const FTransform Approach = Charge(0.f, 4.f, 2.f);
		// swing out past the near side of the weapon instead of cutting through it
		FTransform Around;
		Around.Blend(Magazine(FVector::ZeroVector), Approach, 0.5f);
		Around.AddToTranslation(FVector(0.f, -7.f, 0.f));
		Keys.Add({ (Held + Reach) * 0.5f, Around, false });
		Keys.Add({ Reach, Approach, false });
		Keys.Add({ Weapon.ChargeStartTime, Charge(0.f, 0.f, 0.f), true });
		Keys.Add({ Weapon.ChargeEndTime, Charge(Weapon.ChargePull, 0.f, 0.f), true });
		Keys.Add({ Weapon.ChargeEndTime + 0.1f, Charge(Weapon.ChargePull, 6.f, 1.5f), false });
		Keys.Add({ FMath::Min(Weapon.ChargeEndTime + 0.42f, Weapon.ReloadDuration - 0.02f), Support, true });
		Left = AlongKeys(Keys, State.ReloadTime);
	}
	Left = Left * Gun;
	float LeftAlpha = bRifle ? FMath::SmoothStep(0.1f, 0.45f, State.EquipTime) : FMath::Max(Raised, Reload);

	// ---- a hand signal takes the left hand off the weapon (X forward, Y right, from the left shoulder)
	const FAshfallBodyLanguage& Signal = State.Body;
	if (Signal.GestureWeight > 0.01f && State.ReloadTime < 0.f)
	{
		const float Weight = FMath::SmoothStep(0.f, 1.f, Signal.GestureWeight);
		const FVector Shoulder(0.f, -18.f, -10.f);
		const float Time = Signal.GestureTime;
		FVector Reach(48.f, 0.f, 2.f), Fingers(1.f, 0.f, 0.05f), Palm(0.f, 0.3f, -1.f);
		if (Signal.Gesture == EAshfallGesture::Advance)
		{
			const float Wave = FMath::Sin(Time * 9.f);
			Reach = FVector(20.f + 15.f * Wave, -10.f, 20.f - 7.f * Wave);
			Fingers = FVector(0.3f + 0.6f * Wave, 0.f, 0.9f - 0.5f * Wave);
			Palm = FVector(1.f, 0.f, -0.3f * Wave);
		}
		else if (Signal.Gesture == EAshfallGesture::Halt)
		{
			Reach = FVector(18.f, -14.f, 26.f);
			Fingers = FVector(0.f, 0.f, 1.f);
			Palm = FVector(1.f, 0.f, 0.f);
		}
		else if (Signal.Gesture == EAshfallGesture::Talk)
		{
			const float Wave = FMath::Sin(Time * 5.5f);
			Reach = FVector(26.f + 5.f * FMath::Sin(Time * 3.1f), -6.f + 6.f * Wave, -20.f + 4.f * Wave);
			Fingers = FVector(0.9f, 0.2f * Wave, 0.35f);
			Palm = FVector(0.f, 0.4f, 0.9f);
		}
		const FQuat Turn(FVector::UpVector,
			FMath::DegreesToRadians(Signal.Gesture == EAshfallGesture::Talk ? 0.f : Signal.GestureYaw));
		const FTransform Gesture = LeftHandAt(Anchor + Facing.RotateVector(Shoulder + Turn.RotateVector(Reach)),
			Facing.RotateVector(Turn.RotateVector(Fingers)), Facing.RotateVector(Turn.RotateVector(Palm)));
		Left = Mix(Left, Gesture, Weight);
		LeftAlpha = FMath::Max(LeftAlpha, Weight);
	}
	SolveArm(Pose, FindBone(Bones, TEXT("upperarm_l")), FindBone(Bones, TEXT("lowerarm_l")),
		FindBone(Bones, TEXT("hand_l")), Left, FVector(4.f, -24.f, -34.f), LeftAlpha);
}

void FAshfallWeaponAnimProxy::PoseKneel(FCompactPose& Pose) const
{
	const FBoneContainer& Bones = GetRequiredBones();
	const float Down = FMath::SmoothStep(0.f, 1.f, State.Kneel);

	FCompactPose Base;
	Sample(State.StandPose, Clock, true, Base);
	FCompactPose Knees;
	Sample(State.KneelPose, 0.8f, false, Knees);
	BlendPoses(Base, Knees, Down);
	Pose.CopyBonesFrom(Base);

	// every few seconds the right hand brings a find up and the eyes follow it
	const float Beat = FMath::Fmod(Clock, 4.6f);
	const float Lift = FMath::SmoothStep(2.6f, 3.1f, Beat) * (1.f - FMath::SmoothStep(3.8f, 4.4f, Beat));

	const FVector PitchAxis(1.f, 0.f, 0.f);
	const float Bend = (-18.f + 8.f * Lift + FMath::Sin(Clock * 1.9f) * 1.2f) * Down;
	for (const TCHAR* Name : { TEXT("spine_01"), TEXT("spine_03"), TEXT("spine_05") })
	{
		RotateBone(Pose, FindBone(Bones, Name), FQuat(PitchAxis, FMath::DegreesToRadians(Bend)));
	}
	const FQuat Glance(FVector::UpVector, FMath::DegreesToRadians((FMath::Sin(Clock * 0.9f) * 9.f + 8.f * Lift) * Down));
	RotateBone(Pose, FindBone(Bones, TEXT("head")),
		FQuat(PitchAxis, FMath::DegreesToRadians((-9.f + 5.f * Lift) * Down)) * Glance);

	// the hands work on the floor in front, out of step with each other
	for (const float Side : { 1.f, -1.f })
	{
		const bool bRight = Side > 0.f;
		const int32 Upper = FindBone(Bones, bRight ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		if (Upper == INDEX_NONE)
		{
			continue;
		}
		const FVector Shoulder = BoneInComponent(Pose, FCompactPoseBoneIndex(Upper)).GetLocation();
		const float Phase = bRight ? 0.f : 2.2f;
		FVector Reach(27.f + 7.f * FMath::Sin(Clock * 2.7f + Phase), Side * 3.f + 6.f * FMath::Sin(Clock * 2.0f + Phase * 2.f), 0.f);
		FVector Point = Shoulder + Facing.RotateVector(Reach);
		Point.Z = FMath::Max(Shoulder.Z - 57.f, 8.f) + 4.f * FMath::Abs(FMath::Sin(Clock * 3.6f + Phase));
		FVector Fingers(0.85f, -Side * 0.2f, -0.5f);
		FVector Palm(0.1f, 0.f, -1.f);
		if (bRight && Lift > 0.f)
		{
			Point = FMath::Lerp(Point, Shoulder + Facing.RotateVector(FVector(31.f, -13.f, -19.f)), static_cast<double>(Lift));
			Fingers = FMath::Lerp(Fingers, FVector(0.7f, -0.5f, 0.35f), static_cast<double>(Lift));
			Palm = FMath::Lerp(Palm, FVector(-0.4f, -0.3f, 0.85f), static_cast<double>(Lift));
		}
		const FVector Along = Facing.RotateVector(Fingers).GetSafeNormal();
		const FVector Flat = Facing.RotateVector(Palm).GetSafeNormal();
		// the right hand bone is mirrored: fingers -X, palm +Y
		const FQuat Rotation = bRight ? FRotationMatrix::MakeFromXY(-Along, Flat).ToQuat()
			: FRotationMatrix::MakeFromXY(Along, -Flat).ToQuat();
		const FVector Wrist = Point - Along * 7.5f;
		SolveArm(Pose, Upper, FindBone(Bones, bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l")),
			FindBone(Bones, bRight ? TEXT("hand_r") : TEXT("hand_l")), FTransform(Rotation, Wrist),
			FVector(-14.f, Side * 30.f, -16.f), Down);
	}
}

bool FAshfallWeaponAnimProxy::Evaluate(FPoseContext& Output)
{
	const UAshfallWeaponDefinition* Weapon = State.Weapon;
	if (!Weapon)
	{
		if (State.KneelPose)
		{
			PoseKneel(Output.Pose);
		}
		else
		{
			Output.ResetToRefPose();
		}
		return true;
	}
	const FBoneContainer& Bones = GetRequiredBones();

	FCompactPose Base;
	BuildLegs(Base);
	Output.Pose.CopyBonesFrom(Base);

	// ---- the torso follows the view, takes a little of the recoil and the head looks at a reload
	const FVector PitchAxis(1.f, 0.f, 0.f);
	const float Raised = FMath::SmoothStep(0.f, 1.f, State.RaisedAlpha);
	const float Torso = FMath::Clamp(State.AimPitch, -70.f, 70.f) * Raised / 3.f + State.Kick * 0.06f;
	if (!FMath::IsNearlyZero(Torso))
	{
		for (const TCHAR* Name : { TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04") })
		{
			RotateBone(Output.Pose, FindBone(Bones, Name), FQuat(PitchAxis, FMath::DegreesToRadians(Torso)));
		}
	}

	// the shoulders answer the jolts of a reload, so the whole upper body works with the weapon
	FVector Jolt, Tilt;
	Weapon->SampleReloadMotion(State.ReloadTime, Jolt, Tilt);
	if (!Tilt.IsNearlyZero())
	{
		const FQuat Lean = FQuat(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(-Tilt.Z * 0.07f))
			* FQuat(PitchAxis, FMath::DegreesToRadians(Tilt.X * 0.1f + Jolt.Z * 0.35f));
		RotateBone(Output.Pose, FindBone(Bones, TEXT("spine_03")), Lean);
		RotateBone(Output.Pose, FindBone(Bones, TEXT("head")), Lean.Inverse());
	}

	PoseArms(Output.Pose);

	// being hit throws chest and head, arms and weapon go with them
	if (!State.Flinch.IsNearlyZero(0.05f))
	{
		const FQuat Hit = FQuat(PitchAxis, FMath::DegreesToRadians(State.Flinch.X * 0.5f))
			* FQuat(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(State.Flinch.Y * 0.35f));
		RotateBone(Output.Pose, FindBone(Bones, TEXT("spine_02")), Hit);
		RotateBone(Output.Pose, FindBone(Bones, TEXT("spine_04")), Hit);
		RotateBone(Output.Pose, FindBone(Bones, TEXT("head")), Hit);
	}

	const float Look = Weapon->ReloadWeight(State.ReloadTime);
	if (Look > 0.01f)
	{
		RotateBone(Output.Pose, FindBone(Bones, TEXT("head")), FQuat(PitchAxis, FMath::DegreesToRadians(-14.f * Look)));
	}

	// ---- the head looks around on its own (patrol glances, noises, talking to an ally)
	if (!FMath::IsNearlyZero(State.Body.HeadYaw, 0.5f) || !FMath::IsNearlyZero(State.Body.HeadPitch, 0.5f))
	{
		const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(State.Body.HeadYaw * 0.5f));
		const FQuat Nod(Yaw.RotateVector(PitchAxis), FMath::DegreesToRadians(State.Body.HeadPitch * 0.5f));
		RotateBone(Output.Pose, FindBone(Bones, TEXT("neck_01")), Nod * Yaw);
		RotateBone(Output.Pose, FindBone(Bones, TEXT("head")), Nod * Yaw);
	}

	// ---- montages (dodge roll, hit reactions, death) still play while armed
	float SlotWeight = 0.f, SourceWeight = 0.f, TotalWeight = 0.f;
	GetSlotWeight(SlotName, SlotWeight, SourceWeight, TotalWeight);
	if (SlotWeight > KINDA_SMALL_NUMBER)
	{
		FPoseContext Source(Output);
		Source.Pose.CopyBonesFrom(Output.Pose);
		Source.Curve.CopyFrom(Output.Curve);
		const FAnimationPoseData SourceData(Source);
		FAnimationPoseData OutputData(Output);
		SlotEvaluatePose(SlotName, SourceData, SourceWeight, OutputData, SlotWeight, TotalWeight);
	}
	return true;
}
