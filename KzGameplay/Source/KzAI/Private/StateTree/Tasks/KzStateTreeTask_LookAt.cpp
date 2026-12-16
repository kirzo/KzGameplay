// Copyright 2026 kirzo

#include "StateTree/Tasks/KzStateTreeTask_LookAt.h"
#include "Characters/KzLookAtComponent.h"
#include "StateTreeExecutionContext.h"

namespace
{
	UKzLookAtComponent* FindLookAt(const FKzStateTreeTask_LookAtInstanceData& InstanceData)
	{
		return InstanceData.Actor ? InstanceData.Actor->FindComponentByClass<UKzLookAtComponent>() : nullptr;
	}

	void ApplyLookAt(const FStateTreeExecutionContext& Context, const FKzStateTreeTask_LookAtInstanceData& InstanceData)
	{
		if (UKzLookAtComponent* LookAt = FindLookAt(InstanceData))
		{
			LookAt->AddLookAt(Context.GetOwner(), InstanceData.Target, InstanceData.Socket, InstanceData.Priority);
		}
	}
}

EStateTreeRunStatus FKzStateTreeTask_LookAt::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	ApplyLookAt(Context, Context.GetInstanceData(*this));
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FKzStateTreeTask_LookAt::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	// Every tick: the bound target can change, and a child state's Look At may have taken the request and left
	ApplyLookAt(Context, Context.GetInstanceData(*this));
	return EStateTreeRunStatus::Running;
}

void FKzStateTreeTask_LookAt::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (Transition.ChangeType != EStateTreeStateChangeType::Changed)
	{
		return;
	}

	if (UKzLookAtComponent* LookAt = FindLookAt(Context.GetInstanceData(*this)))
	{
		LookAt->RemoveLookAt(Context.GetOwner());
	}
}