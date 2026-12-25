// Copyright 2026 kirzo

#include "StateTree/Tasks/KzStateTreeTask_Input.h"
#include "StateTreeExecutionContext.h"
#include "GameFramework/Actor.h"

EStateTreeRunStatus FKzStateTreeTask_PressInput::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (Transition.ChangeType != EStateTreeStateChangeType::Changed)
	{
		return EStateTreeRunStatus::Running;
	}

	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	return InstanceData.Presses.Begin(InstanceData.Actor, InstanceData.GetSettings()) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FKzStateTreeTask_PressInput::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.Presses.Update(InstanceData.Actor, InstanceData.GetSettings());
	return EStateTreeRunStatus::Running;
}

void FKzStateTreeTask_PressInput::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (Transition.ChangeType == EStateTreeStateChangeType::Changed)
	{
		FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
		InstanceData.Presses.End(InstanceData.Actor, InstanceData.GetSettings());
	}
}

#if WITH_EDITOR
FText FKzStateTreeTask_PressInput::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	const FInstanceDataType* InstanceData = InstanceDataView.GetPtr<FInstanceDataType>();
	if (!InstanceData || InstanceData->Inputs.IsEmpty())
	{
		return FText::FromString("<b>Press Input</b>");
	}
	return FText::Format(FText::FromString("<b>{0}</b>"), FText::FromString(FKzInputPresses::Describe(InstanceData->GetSettings())));
}
#endif // WITH_EDITOR