// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Combo.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitInputTag.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatTags.h"
#include "Combat/KzComboGraph.h"
#include "Combat/KzComboInstance.h"
#include "Equipment/KzEquipmentComponent.h"
#include "GameFramework/Pawn.h"
#include "Items/Fragments/KzItemFragment_Attack.h"
#include "Items/KzItemDefinition.h"

UKzGameplayAbility_Combo::UKzGameplayAbility_Combo()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	ActivationOwnedTags.AddTag(KzTags::Combat::State_Attacking);
}

void UKzGameplayAbility_Combo::PreActivate(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, FOnGameplayAbilityEnded::FDelegate* OnGameplayAbilityEndedDelegate, const FGameplayEventData* TriggerEventData)
{
	// Activating cancels what its Cancel Abilities with Tag name, and their tags with them, such as State.Dodging from the dodge it cuts.
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	StartTags = ASC ? ASC->GetOwnedGameplayTags() : FGameplayTagContainer();
	Super::PreActivate(Handle, ActorInfo, ActivationInfo, OnGameplayAbilityEndedDelegate, TriggerEventData);
}

void UKzGameplayAbility_Combo::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AActor* Avatar = GetAvatarActorFromActorInfo();
	const UKzEquipmentComponent* Equipment = Avatar && WeaponSlot.IsValid() ? Avatar->FindComponentByClass<UKzEquipmentComponent>() : nullptr;
	const FKzItemInstance* Equipped = Equipment ? Equipment->FindItemInSlot(WeaponSlot) : nullptr;
	const UKzItemDefinition* ItemDef = Equipped && Equipped->IsValid() ? Equipped->ItemDef.Get() : nullptr;
	const UKzItemFragment_Attack* Attack = ItemDef ? ItemDef->FindFragmentByClass<UKzItemFragment_Attack>() : nullptr;

	UKzComboGraph* GrantedCombo = Cast<UKzComboGraph>(GetCurrentSourceObject());
	UKzComboGraph* Combo = Attack ? Attack->Combo.LoadSynchronous() : GrantedCombo ? GrantedCombo : UnarmedCombo.Get();
	if (!Combo || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Item = Attack ? ItemDef : nullptr;

	FKzComboContext Context;
	Context.Mesh = ActorInfo->SkeletalMeshComponent.Get();
	Context.User = Avatar;
	Context.Item = Item;
	Context.StartTags = StartTags;
	if (Attack && Equipped)
	{
		Context.Weapon = Equipped->SpawnedActor ? Equipped->SpawnedActor->GetRootComponent() : Equipped->SpawnedComponent.Get();
	}

	// The input that activated it: the event's when triggered by one, else whichever of the combo's is held.
	FGameplayTag Input = TriggerEventData && Combo->Inputs.Contains(TriggerEventData->EventTag) ? TriggerEventData->EventTag : FGameplayTag();
	for (int32 Index = 0; !Input.IsValid() && Index < Combo->Inputs.Num(); ++Index)
	{
		if (IsInputPressed(Combo->Inputs[Index]))
		{
			Input = Combo->Inputs[Index];
		}
	}
	if (!Input.IsValid() && !Combo->Inputs.IsEmpty())
	{
		Input = Combo->Inputs[0];
	}

	SetCancelBlocked(CancelableBy, true);
	Instance = UKzComboInstance::StartCombo(Combo, Context, Input, GetAttackDirection());
	if (!Instance)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Instance->OnHit.AddDynamic(this, &UKzGameplayAbility_Combo::OnComboHit);
	Instance->OnEnded.AddDynamic(this, &UKzGameplayAbility_Combo::OnComboEnded);
	Instance->OnCancelable.AddDynamic(this, &UKzGameplayAbility_Combo::OnCancelable);

	UAbilityTask_WaitInputTag* WaitInput = UAbilityTask_WaitInputTag::WaitInputTag(this, FGameplayTagContainer::CreateFromArray(Combo->Inputs), false);
	WaitInput->OnPressed.AddDynamic(this, &UKzGameplayAbility_Combo::OnInputPressed);
	WaitInput->ReadyForActivation();
}

void UKzGameplayAbility_Combo::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (Instance)
	{
		Instance->OnHit.RemoveAll(this);
		Instance->OnEnded.RemoveAll(this);
		Instance->OnCancelable.RemoveAll(this);
		Instance->Stop();
		Instance = nullptr;
	}
	SetCancelBlocked(CancelableBy, false);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UKzGameplayAbility_Combo::OnInputPressed(FGameplayTag Input)
{
	if (Instance)
	{
		Instance->Press(Input, GetAttackDirection());
	}
}

FVector UKzGameplayAbility_Combo::GetAttackDirection() const
{
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	return Pawn && Pawn->IsPlayerControlled() ? GetMoveInput() : FVector::ZeroVector;
}

void UKzGameplayAbility_Combo::OnComboHit(const FKzComboHit& Hit)
{
	UKzCombatLibrary::ApplyComboHit(GetAvatarActorFromActorInfo(), Hit, Item);
}

void UKzGameplayAbility_Combo::OnComboEnded(bool bInterrupted)
{
	K2_EndAbility();
}

void UKzGameplayAbility_Combo::OnCancelable(bool bCancelable)
{
	SetCancelBlocked(CancelableBy, !bCancelable);
}