// Copyright 2026 kirzo

#include "Animation/KzAnimNode_LookAt.h"
#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"

void FKzAnimNode_LookAt::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& BoneContainer = Output.Pose.GetPose().GetBoneContainer();
	const FTransform& ComponentTransform = Output.AnimInstanceProxy->GetComponentTransform();
	FVector Target = ComponentTransform.InverseTransformPosition(LookAtLocation);
	const FVector WorldUp = ComponentTransform.InverseTransformVectorNoScale(FVector::UpVector);
	const FVector Forward = ForwardAxis.GetSafeNormal();
	const FVector Up = FVector::VectorPlaneProject(UpAxis, Forward).GetSafeNormal();

	TArray<FTransform, TInlineAllocator<8>> Transforms;
	for (const FKzLookAtBone& Link : Chain)
	{
		Transforms.Add(Output.Pose.GetComponentSpaceTransform(Link.Bone.GetCompactPoseIndex(BoneContainer)));
	}

	if (MaxAngle > 0.0f && !Transforms.IsEmpty())
	{
		const FVector Pivot = Transforms.Last().GetLocation();
		const FVector Facing = Transforms.Last().TransformVectorNoScale(Forward);
		const FVector ToTarget = Target - Pivot;
		const FVector Direction = ToTarget.GetSafeNormal();
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Facing, Direction), -1.0, 1.0));
		const double Max = FMath::DegreesToRadians(MaxAngle);
		if (!Direction.IsZero() && Angle > Max)
		{
			Target = Pivot + FVector::SlerpNormals(Facing, Direction, Max / Angle) * ToTarget.Size();
		}
	}

	for (int32 Index = 0; Index < Transforms.Num(); ++Index)
	{
		const FVector Pivot = Transforms[Index].GetLocation();
		const FVector ToTarget = (Target - Pivot).GetSafeNormal();
		if (ToTarget.IsZero())
		{
			continue;
		}

		const FQuat Aim = FQuat::FindBetweenNormals(Transforms[Index].TransformVectorNoScale(Forward), ToTarget);

		// Rolls about where it now looks, bringing its up as near the world's as it can be
		FQuat Roll = FQuat::Identity;
		const FVector WantedUp = FVector::VectorPlaneProject(WorldUp, ToTarget).GetSafeNormal();
		if (!WantedUp.IsZero())
		{
			const FVector AimedUp = Aim.RotateVector(Transforms[Index].TransformVectorNoScale(Up));
			const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(AimedUp, WantedUp), ToTarget), FVector::DotProduct(AimedUp, WantedUp));
			Roll = FQuat(ToTarget, Angle * Level);
		}

		const FQuat Turn = FQuat::Slerp(FQuat::Identity, Roll * Aim, Chain[Index].Weight);

		// The bones below it go with it
		for (int32 Below = Index; Below < Transforms.Num(); ++Below)
		{
			FTransform& Transform = Transforms[Below];
			Transform.SetLocation(Pivot + Turn.RotateVector(Transform.GetLocation() - Pivot));
			Transform.SetRotation((Turn * Transform.GetRotation()).GetNormalized());
		}
	}

	for (int32 Index = 0; Index < Transforms.Num(); ++Index)
	{
		OutBoneTransforms.Add(FBoneTransform(Chain[Index].Bone.GetCompactPoseIndex(BoneContainer), Transforms[Index]));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

bool FKzAnimNode_LookAt::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	const FVector Forward = ForwardAxis.GetSafeNormal();
	const FVector Up = UpAxis.GetSafeNormal();
	if (Chain.IsEmpty() || Forward.IsZero() || Up.IsZero() || FVector::Parallel(Forward, Up))
	{
		return false;
	}

	for (int32 Index = 0; Index < Chain.Num(); ++Index)
	{
		if (!Chain[Index].Bone.IsValidToEvaluate(RequiredBones))
		{
			return false;
		}

		// Turning a bone carries the ones below it: each must be under the one before
		if (Index > 0 && !RequiredBones.BoneIsChildOf(Chain[Index].Bone.GetCompactPoseIndex(RequiredBones), Chain[Index - 1].Bone.GetCompactPoseIndex(RequiredBones)))
		{
			return false;
		}
	}
	return true;
}

void FKzAnimNode_LookAt::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FKzLookAtBone& Link : Chain)
	{
		Link.Bone.Initialize(RequiredBones);
	}
}