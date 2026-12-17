// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "BoneContainer.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "KzAnimNode_LookAt.generated.h"

/** A bone of a Kz Look At chain and its share of the turn. */
USTRUCT()
struct KZGAMEPLAY_API FKzLookAtBone
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look At")
	FBoneReference Bone;

	/** How much of what is left of the turn it takes. 1 on the last, so the chain ends on the target. */
	UPROPERTY(EditAnywhere, Category = "Look At", meta = (ClampMin = 0, ClampMax = 1))
	float Weight = 1.0f;
};

/**
 * Turns a chain of bones, such as spine, neck and head, to look at a point, each by its share, and rolls them upright as they turn.
 * The engine's Look At turns by the shortest way, which keeps the pose's roll and adds its own: a tilted pose looks off target.
 * Location and Alpha usually come from a Look At component.
 */
USTRUCT(BlueprintInternalUseOnly)
struct KZGAMEPLAY_API FKzAnimNode_LookAt : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	/** Where to look, in world space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (PinShownByDefault))
	FVector LookAtLocation = FVector::ZeroVector;

	/** From the base of the chain to its end, each below the one before, such as Spine2, Neck and Head. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	TArray<FKzLookAtBone> Chain;

	/** The axis the bones face along, in their own space. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	FVector ForwardAxis = FVector::ForwardVector;

	/** The axis the bones point up along, in their own space. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	FVector UpAxis = FVector::UpVector;

	/** How much it rolls the bones upright as they turn: 0 leaves the roll of the pose and of the turn, 1 keeps them level with the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (ClampMin = 0, ClampMax = 1, PinHiddenByDefault))
	float Level = 1.0f;

	/** How far the last bone may turn from where the animation has it: past it, the chain looks at the edge. 0, no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (ClampMin = 0, ClampMax = 180, Units = "Degrees", PinHiddenByDefault))
	float MaxAngle = 45.0f;

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;

private:
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
};