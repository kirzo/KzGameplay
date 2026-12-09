// Copyright 2026 kirzo

#include "HUD/ScriptableTask_HideUILayers.h"
#include "Components/ActorComponent.h"
#include "KzHUD.h"

void UScriptableTask_HideUILayers::BeginTask()
{
	UObject* Owner = GetOwner();
	const UActorComponent* Component = Cast<UActorComponent>(Owner);
	AKzHUD* HUD = Cast<AKzHUD>(Component ? Component->GetOwner() : Owner);
	if (!HUD)
	{
		HUD = AKzHUD::Get(Owner);
	}

	if (HUD)
	{
		for (const FGameplayTag& Layer : Layers)
		{
			HUD->PushLayerHidden(Layer, this);
		}
		HiddenOn = HUD;
		HiddenLayers = Layers;
	}

	Finish();
}

void UScriptableTask_HideUILayers::ResetTask()
{
	if (AKzHUD* HUD = HiddenOn.Get(); HUD && bRevertOnReset)
	{
		for (const FGameplayTag& Layer : HiddenLayers)
		{
			HUD->RemoveLayerHidden(Layer, this);
		}
	}
	HiddenOn.Reset();
	HiddenLayers.Reset();
}

#if WITH_EDITOR
FText UScriptableTask_HideUILayers::GetDisplayTitle() const
{
	return Layers.IsEmpty() ? INVTEXT("Hide UI Layers") : FText::Format(INVTEXT("Hide {0}"), FText::FromString(Layers.ToStringSimple()));
}
#endif