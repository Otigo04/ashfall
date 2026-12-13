#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"
#include "AnimationRuntime.h"

/** Small helpers for the poses that are assembled in code (weapon poses, zombies). */
namespace AshfallPose
{
	/** The mannequin faces +Y in component space; this turns "X forward, Y right, Z up" into component space. */
	inline FQuat MeshFacing()
	{
		return FQuat(FVector::UpVector, UE_HALF_PI);
	}

	inline int32 FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		if (MeshIndex == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)).GetInt();
	}

	inline FTransform BoneInComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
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
	inline void RotateBone(FCompactPose& Pose, int32 Bone, const FQuat& Delta)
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

	/** Turns Bone so that the line to Child points along Direction (component space). Alpha 0 keeps the animated pose. */
	inline void PointBone(FCompactPose& Pose, int32 Bone, int32 Child, const FVector& Direction, float Alpha)
	{
		if (Alpha <= 0.001f || Bone == INDEX_NONE || Child == INDEX_NONE)
		{
			return;
		}
		const FVector From = BoneInComponent(Pose, FCompactPoseBoneIndex(Bone)).GetLocation();
		const FVector To = BoneInComponent(Pose, FCompactPoseBoneIndex(Child)).GetLocation();
		const FQuat Full = FQuat::FindBetweenNormals((To - From).GetSafeNormal(), Direction.GetSafeNormal());
		RotateBone(Pose, Bone, FQuat::Slerp(FQuat::Identity, Full, FMath::Min(Alpha, 1.f)));
	}

	inline FTransform Mix(const FTransform& A, const FTransform& B, float Alpha)
	{
		FTransform Result;
		Result.Blend(A, B, FMath::Clamp(Alpha, 0.f, 1.f));
		Result.NormalizeRotation();
		return Result;
	}

	inline void BlendPoses(FCompactPose& Base, const FCompactPose& Other, float Alpha)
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
}
