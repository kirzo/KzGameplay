// Copyright 2026 kirzo

#include "World/KzWorldScriptables.h"
#include "Misc/KzToggleable.h"
#include "ScriptablePropertyUtilities.h"
#include "GameFramework/Actor.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"

void UScriptableTask_SetDataLayer::BeginTask()
{
	UDataLayerManager* Manager = UDataLayerManager::GetDataLayerManager(this);
	const UDataLayerInstance* Instance = Manager && DataLayer ? Manager->GetDataLayerInstanceFromAsset(DataLayer) : nullptr;
	if (Instance)
	{
		Previous = Manager->GetDataLayerInstanceRuntimeState(Instance);
		Manager->SetDataLayerInstanceRuntimeState(Instance, State, bRecursive);
	}
	Finish();
}

void UScriptableTask_SetDataLayer::ResetTask()
{
	UDataLayerManager* Manager = UDataLayerManager::GetDataLayerManager(this);
	const UDataLayerInstance* Instance = Manager && DataLayer ? Manager->GetDataLayerInstanceFromAsset(DataLayer) : nullptr;
	if (bRevertOnReset && Previous.IsSet() && Instance)
	{
		Manager->SetDataLayerInstanceRuntimeState(Instance, Previous.GetValue(), bRecursive);
	}
	Previous.Reset();
}

AActor* UScriptableTask_SetEnabled::ResolveTarget() const
{
	const bool bBound = GetPropertyBindings().Bindings.ContainsByPredicate([](const FScriptablePropertyBinding& Binding)
	{
		return Binding.TargetPath.NumSegments() > 0 && Binding.TargetPath.GetSegment(0).GetName() == GET_MEMBER_NAME_CHECKED(UScriptableTask_SetEnabled, Target);
	});
	return Target || bBound ? Target.Get() : FScriptablePropertyUtilities::GetExposedActor(this);
}

void UScriptableTask_SetEnabled::BeginTask()
{
	AActor* Actor = ResolveTarget();
	if (Actor && Actor->Implements<UKzToggleable>())
	{
		IKzToggleable::Execute_SetEnabled(Actor, bEnable);
		bApplied = true;
	}
	Finish();
}

void UScriptableTask_SetEnabled::ResetTask()
{
	AActor* Actor = bRevertOnReset && bApplied ? ResolveTarget() : nullptr;
	if (Actor)
	{
		IKzToggleable::Execute_SetEnabled(Actor, !bEnable);
	}
	bApplied = false;
}

#if WITH_EDITOR
FText UScriptableTask_SetDataLayer::GetDisplayTitle() const
{
	const FText StateText = StaticEnum<EDataLayerRuntimeState>()->GetDisplayNameTextByValue(static_cast<int64>(State));
	return FText::Format(INVTEXT("Set Data Layer {0} {1}"), DataLayer ? FText::FromString(DataLayer->GetName()) : INVTEXT("(none)"), StateText);
}

FText UScriptableTask_SetEnabled::GetDisplayTitle() const
{
	FString TargetName;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(UScriptableTask_SetEnabled, Target), TargetName))
	{
		TargetName = Target ? Target->GetActorLabel() : TEXT("Self");
	}
	return FText::Format(bEnable ? INVTEXT("Enable {0}") : INVTEXT("Disable {0}"), FText::FromString(TargetName));
}
#endif