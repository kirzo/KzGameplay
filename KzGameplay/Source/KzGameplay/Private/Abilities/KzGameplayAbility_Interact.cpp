// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Interact.h"
#include "Abilities/Tasks/AbilityTask_MoveToLocationUsingInput.h"
#include "AbilitySystemComponent.h"
#include "Animation/KzAnimationSource.h"
#include "GameFramework/Pawn.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractorComponent.h"
#include "Interaction/KzInteractionTags.h"
#include "GameFramework/Actor.h"

UKzGameplayAbility_Interact::UKzGameplayAbility_Interact()
{
	// Only the machine that scans knows the focus, and the interactor asks the authority for the interaction itself
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	SetAssetTags(FGameplayTagContainer(KzTags::Interaction::Ability_Interact.GetTag()));

	FKzAbilityInput Binding;
	Binding.InputTag = KzTags::Interaction::Input_Interact;
	Binding.Policy = EKzAbilityInputPolicy::ActivateAndListen;
	InputBindings.Add(Binding);

	UKzAnimationSource_MontageByQuery* Step = CreateDefaultSubobject<UKzAnimationSource_MontageByQuery>(TEXT("StepAnimation"));
	Step->Query.RequireTags.AddTag(KzTags::Interaction::Animation_Step);
	StepAnimation = Step;
}

bool UKzGameplayAbility_Interact::CanKeepInput(const FGameplayAbilityActorInfo* ActorInfo) const
{
	const UKzInteractorComponent* Interactor = GetInteractor(ActorInfo);
	return Interactor && Interactor->GetCurrentFocus();
}

bool UKzGameplayAbility_Interact::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const UKzInteractorComponent* Interactor = GetInteractor(ActorInfo);
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags) && Interactor && Interactor->GetCurrentFocus();
}

void UKzGameplayAbility_Interact::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	UKzInteractorComponent* Interactor = GetInteractor(ActorInfo);
	if (!Interactor || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// A focus that cannot be used is refused at once, which also tells the player why. Only a pawn can walk there
	UKzInteractableComponent* Focus = Interactor->GetCurrentFocus();
	APawn* Pawn = Cast<APawn>(ActorInfo->AvatarActor.Get());
	FKzTransformSource Spot;
	if (bApproachSpot && Focus && Interactor->IsFocusAvailable() && Pawn && Focus->GetInteractionSpot(Spot, Pawn))
	{
		ApproachTarget = Focus;
		SetApproaching(true);
		UAbilityTask_MoveToLocationUsingInput* Approach = UAbilityTask_MoveToLocationUsingInput::MoveToLocationUsingInput(this, NAME_None, Spot, EKzTargetVerticalAlignment::AlignFeetToFloor, 0.0f, ApproachTimeout, true, true);
		Approach->StepAnimation = StepAnimation;
		Approach->OnTargetReached.AddDynamic(this, &UKzGameplayAbility_Interact::OnApproached);
		Approach->ReadyForActivation();
		return;
	}

	Interactor->Interact();
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UKzGameplayAbility_Interact::OnApproached(bool bWasTeleported)
{
	// Arrived: what the interaction starts must not see it still walking. Taken or blocked on the way, it is refused like any other interaction
	SetApproaching(false);
	if (UKzInteractorComponent* Interactor = GetInteractor(CurrentActorInfo))
	{
		Interactor->InteractWith(ApproachTarget);
	}
	ApproachTarget = nullptr;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UKzGameplayAbility_Interact::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Cancelled on the way, the walk ends here
	SetApproaching(false);
	ApproachTarget = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UKzGameplayAbility_Interact::SetApproaching(bool bInApproaching)
{
	UAbilitySystemComponent* AbilitySystem = bApproaching != bInApproaching ? GetAbilitySystemComponentFromActorInfo() : nullptr;
	if (!AbilitySystem)
	{
		return;
	}

	bApproaching = bInApproaching;
	if (bApproaching)
	{
		AbilitySystem->AddLooseGameplayTag(KzTags::Interaction::State_Approaching);
	}
	else
	{
		AbilitySystem->RemoveLooseGameplayTag(KzTags::Interaction::State_Approaching);
	}
}

UKzInteractorComponent* UKzGameplayAbility_Interact::GetInteractor(const FGameplayAbilityActorInfo* ActorInfo)
{
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	return Avatar ? Avatar->FindComponentByClass<UKzInteractorComponent>() : nullptr;
}