// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "AnimGraphNode_SkeletalControlBase.h"
#include "Animation/KzAnimNode_LookAt.h"
#include "KzAnimGraphNode_LookAt.generated.h"

UCLASS(meta = (Keywords = "Look At, Aim, Head, Track"))
class UKzAnimGraphNode_LookAt : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Settings")
	FKzAnimNode_LookAt Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};