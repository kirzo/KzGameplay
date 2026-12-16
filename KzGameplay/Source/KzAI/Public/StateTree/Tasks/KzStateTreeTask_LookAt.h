// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "KzStateTreeTask_LookAt.generated.h"

USTRUCT()
struct FKzStateTreeTask_LookAtInstanceData
{
	GENERATED_BODY()

	/** The pawn that looks, through its Look At. */
	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AActor> Actor = nullptr;

	/** What it looks at while the state is active, such as the AI's target. None stops looking. */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<AActor> Target = nullptr;

	/** On the target's mesh. None looks at its eyes. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Socket;

	/** Over the pawn's other requests with a lower one. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	int32 Priority = 0;
};

/**
 * Makes the pawn's Look At look at the target while the state is active, following the target as its binding changes. A pawn without a
 * Look At ignores it, so one tree serves characters that look and characters that don't. The tree is the request's source: of two at
 * once, such as in a state and its child, the child's wins.
 */
USTRUCT(meta = (DisplayName = "Look At", Category = "KzAI|Animation"))
struct KZAI_API FKzStateTreeTask_LookAt : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FKzStateTreeTask_LookAtInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};