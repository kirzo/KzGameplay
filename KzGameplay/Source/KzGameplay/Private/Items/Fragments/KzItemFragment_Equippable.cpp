// Copyright 2026 kirzo

#include "Items/Fragments/KzItemFragment_Equippable.h"
#include "AbilitySystemComponent.h"
#include "Equipment/KzEquipListener.h"
#include "Equipment/KzEquipmentComponent.h"
#include "Items/KzItemComponent.h"
#include "Items/KzItemDefinition.h"
#include "GameFramework/Actor.h"

TOptional<float> FKzAttributeParameter::GetValue(const UAbilitySystemComponent& ASC) const
{
	bool bFound = false;
	float Value = Attribute.IsValid() ? ASC.GetGameplayAttributeValue(Attribute, bFound) : 0.0f;
	if (!bFound)
	{
		return {};
	}

	if (MaxAttribute.IsValid())
	{
		const float Max = ASC.GetGameplayAttributeValue(MaxAttribute, bFound);
		if (!bFound || Max <= 0.0f)
		{
			return {};
		}
		Value = FMath::Clamp(Value / Max, 0.0f, 1.0f);
	}
	return bInvert ? 1.0f - Value : Value;
}

UKzItemFragment_Equippable::UKzItemFragment_Equippable()
{
	OnEquippedAction.AddContextProperty<AActor*>(TEXT("Instigator"));
	OnEquippedAction.AddContextProperty<UKzEquipmentComponent*>(TEXT("Equipment"));
	OnEquippedAction.AddContextProperty<UKzItemComponent*>(TEXT("Item"));
	OnEquippedAction.AddContextProperty<AActor*>(TEXT("ItemActor"));
}

void UKzItemFragment_Equippable::NotifyEquipped(const FKzEquipEvent& Event) const
{
	if (const UKzItemDefinition* Item = GetTypedOuter<UKzItemDefinition>())
	{
		for (const UKzItemFragment* Fragment : Item->Fragments)
		{
			if (Fragment && Fragment->Implements<UKzEquipListener>())
			{
				IKzEquipListener::Execute_OnEquipped(Fragment, Event);
			}
		}
	}
}

void UKzItemFragment_Equippable::NotifyUnequipped(const FKzEquipEvent& Event) const
{
	if (const UKzItemDefinition* Item = GetTypedOuter<UKzItemDefinition>())
	{
		for (const UKzItemFragment* Fragment : Item->Fragments)
		{
			if (Fragment && Fragment->Implements<UKzEquipListener>())
			{
				IKzEquipListener::Execute_OnUnequipped(Fragment, Event);
			}
		}
	}
}