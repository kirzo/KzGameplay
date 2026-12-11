// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Block.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitInputTag.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/KzAnimationSource.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatNotifies.h"
#include "Combat/KzCombatTags.h"
#include "Engine/World.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "Items/Fragments/KzItemFragment_Defense.h"
#include "TimerManager.h"

UKzGameplayAbility_Block::UKzGameplayAbility_Block()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	ActivationBlockedTags.AddTag(KzTags::Combat::State_Dead);
}

UKzGameplayAbility_Block* UKzGameplayAbility_Block::FindActive(const AActor* Avatar)
{
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Avatar);
	if (!ASC)
	{
		return nullptr;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (UKzGameplayAbility_Block* Block = Spec.IsActive() ? Cast<UKzGameplayAbility_Block>(Spec.GetPrimaryInstance()) : nullptr)
		{
			return Block;
		}
	}
	return nullptr;
}

bool UKzGameplayAbility_Block::WouldBreak(const UKzItemFragment_Defense& Defense, float GuardDamage) const
{
	return Defense.Guard > 0.0f && GuardWear + GuardDamage >= Defense.Guard;
}

void UKzGameplayAbility_Block::WearGuard(float GuardDamage)
{
	GuardWear += FMath::Max(GuardDamage, 0.0f);
}

void UKzGameplayAbility_Block::BreakGuard(const UKzItemFragment_Defense& Defense)
{
	// Whole again by the time it can be raised
	GuardWear = 0.0f;

	const AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (World && ASC && Defense.BrokenTime > 0.0f)
	{
		if (!bBroken)
		{
			bBroken = true;
			ASC->AddLooseGameplayTag(KzTags::Combat::State_GuardBroken);
		}
		// On the ability system: ending an ability clears every timer bound to it, and the break ends this one
		const TWeakObjectPtr<UKzGameplayAbility_Block> WeakThis(this);
		World->GetTimerManager().SetTimer(BrokenTimer, FTimerDelegate::CreateWeakLambda(ASC, [WeakThis]()
		{
			if (UKzGameplayAbility_Block* Block = WeakThis.Get())
			{
				Block->EndBroken();
			}
		}), Defense.BrokenTime, false);
	}

	if (IsActive())
	{
		K2_CancelAbility();
	}
}

bool UKzGameplayAbility_Block::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
	{
		return false;
	}
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

void UKzGameplayAbility_Block::EndBroken()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC && bBroken)
	{
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_GuardBroken);
	}
	bBroken = false;
}

void UKzGameplayAbility_Block::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// What came back of the guard while it was down
	const UKzItemFragment_Defense* Defense = UKzCombatLibrary::FindHeldDefense(*Avatar);
	if (Defense && Defense->GuardRecovery == EKzGuardRecovery::OverTime)
	{
		const double Recovering = FMath::Max(World->GetTimeSeconds() - LoweredAt - Defense->RecoveryDelay, 0.0);
		GuardWear = FMath::Max(GuardWear - Defense->RecoveryRate * static_cast<float>(Recovering), 0.0f);
	}
	else
	{
		GuardWear = 0.0f;
	}

	bRaised = true;
	SetBlocking(true);
	const float ParrySeconds = Defense && Defense->ParryAngle > 0.0f ? Defense->ParryWindow.ToSeconds(nullptr) : 0.0f;
	if (ParrySeconds > 0.0f)
	{
		SetParrying(true);
		World->GetTimerManager().SetTimer(ParryTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { SetParrying(false); }), ParrySeconds, false);
	}

	UAbilityTask_WaitInputTag* Release = UAbilityTask_WaitInputTag::WaitInputTag(this, FGameplayTagContainer());
	Release->OnReleased.AddDynamic(this, &UKzGameplayAbility_Block::OnInputReleased);
	Release->ReadyForActivation();

	UAbilityTask_WaitGameplayEvent* Parry = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, KzTags::Combat::Reaction_Parry);
	Parry->EventReceived.AddDynamic(this, &UKzGameplayAbility_Block::OnParry);
	Parry->ReadyForActivation();
}

void UKzGameplayAbility_Block::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (UWorld* World = Avatar ? Avatar->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(ParryTimer);
		World->GetTimerManager().ClearTimer(LowerTimer);
		if (bRaised)
		{
			LoweredAt = World->GetTimeSeconds();
		}
	}
	bRaised = false;

	if (LowerPlay)
	{
		LowerPlay->OnNotify.RemoveAll(this);
		LowerPlay->OnBlendOut.RemoveAll(this);
		LowerPlay->OnEnded.RemoveAll(this);
		if (bWasCancelled)
		{
			LowerPlay->Stop(0.2f);
		}
		LowerPlay.Reset();
	}
	StopParry(bWasCancelled);
	SetBlocking(false);
	SetParrying(false);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UKzGameplayAbility_Block::OnInputReleased(FGameplayTag ReleasedTag)
{
	// A parry plays out first
	if (bRaised && !ParryPlay)
	{
		Lower();
	}
}

void UKzGameplayAbility_Block::OnParry(FGameplayEventData Payload)
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	if (!Avatar || !ActorInfo || !bRaised || ParryPlay)
	{
		return;
	}

	// One parry for each raise
	SetParrying(false);
	Avatar->GetWorldTimerManager().ClearTimer(ParryTimer);

	const AActor* Instigator = Payload.Instigator.Get();
	const FVector ToInstigator = Instigator ? (Instigator->GetActorLocation() - Avatar->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	if (!ToInstigator.IsNearlyZero())
	{
		const FRotator Current = Avatar->GetActorRotation();
		Avatar->SetActorRotation(FRotator(Current.Pitch, ToInstigator.Rotation().Yaw, Current.Roll));
	}

	FKzAnimationContext Context;
	Context.Mesh = ActorInfo->SkeletalMeshComponent.Get();
	Context.User = Avatar;
	Context.Tags.AddTag(KzTags::Combat::Reaction_Parry);
	Context.Tags.AppendTags(Payload.InstigatorTags);
	ParryPlay = ParryAnimation ? ParryAnimation->Play(Context) : nullptr;
	if (!ParryPlay)
	{
		return;
	}
	CancelWindows = 0;
	ParryPlay->OnNotify.AddUObject(this, &UKzGameplayAbility_Block::OnParryNotify);
	ParryPlay->OnBlendOut.AddUObject(this, &UKzGameplayAbility_Block::FinishParry);
	ParryPlay->OnEnded.AddWeakLambda(this, [this](bool) { FinishParry(); });

	if (UKzInputHandlerComponent* InputHandler = Avatar->FindComponentByClass<UKzInputHandlerComponent>())
	{
		InputHandler->PushInputIgnore(KzTags::Input::Move, GetFName(), true, 0);
		IgnoredInput = InputHandler;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AbilityActivatedCallbacks.AddUObject(this, &UKzGameplayAbility_Block::OnAbilityActivated);
	}
}

void UKzGameplayAbility_Block::OnParryNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration)
{
	const UKzAnimNotifyState_CancelWindow* Window = Cast<UKzAnimNotifyState_CancelWindow>(Notify);
	if (!Window || !Window->bAbilities)
	{
		return;
	}

	CancelWindows = FMath::Max(CancelWindows + (bBegin ? 1 : -1), 0);
	SetBlocking(CancelWindows == 0 && IsHeld());

	// Last, since what it lets in may end this ability right here
	if (bBegin)
	{
		Window->ReplayInput(GetAvatarActorFromActorInfo());
	}
}

void UKzGameplayAbility_Block::OnAbilityActivated(UGameplayAbility* Ability)
{
	// Something that came in through the open guard, an attack or a hit, takes over
	if (Ability != this && CancelWindows > 0)
	{
		K2_EndAbility();
	}
}

void UKzGameplayAbility_Block::FinishParry()
{
	if (!ParryPlay)
	{
		return;
	}

	StopParry(false);
	if (IsHeld())
	{
		SetBlocking(true);
	}
	else
	{
		Lower();
	}
}

void UKzGameplayAbility_Block::StopParry(bool bStop)
{
	if (ParryPlay)
	{
		ParryPlay->OnNotify.RemoveAll(this);
		ParryPlay->OnBlendOut.RemoveAll(this);
		ParryPlay->OnEnded.RemoveAll(this);
		if (bStop)
		{
			ParryPlay->Stop(0.2f);
		}
		ParryPlay.Reset();
	}
	CancelWindows = 0;

	if (UKzInputHandlerComponent* InputHandler = IgnoredInput.Get())
	{
		InputHandler->RemoveInputIgnore(KzTags::Input::Move, GetFName());
	}
	IgnoredInput.Reset();

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AbilityActivatedCallbacks.RemoveAll(this);
	}
}

void UKzGameplayAbility_Block::OnLowerNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration)
{
	// The guard is down from here on, though the animation plays on
	const UKzAnimNotifyState_CancelWindow* Window = Cast<UKzAnimNotifyState_CancelWindow>(Notify);
	if (bBegin && Window && Window->bAbilities)
	{
		K2_EndAbility();
	}
}

void UKzGameplayAbility_Block::Lower()
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		K2_EndAbility();
		return;
	}

	bRaised = false;
	LoweredAt = World->GetTimeSeconds();
	SetBlocking(false);
	SetParrying(false);
	World->GetTimerManager().ClearTimer(ParryTimer);

	FKzAnimationContext Context;
	Context.Mesh = GetCurrentActorInfo() ? GetCurrentActorInfo()->SkeletalMeshComponent.Get() : nullptr;
	Context.User = Avatar;
	LowerPlay = LowerAnimation ? LowerAnimation->Play(Context) : nullptr;
	if (LowerPlay)
	{
		LowerPlay->OnNotify.AddUObject(this, &UKzGameplayAbility_Block::OnLowerNotify);
		LowerPlay->OnBlendOut.AddWeakLambda(this, [this]() { K2_EndAbility(); });
		LowerPlay->OnEnded.AddWeakLambda(this, [this](bool) { K2_EndAbility(); });
		return;
	}

	const float Seconds = LowerTime.ToSeconds(nullptr);
	if (Seconds > 0.0f)
	{
		World->GetTimerManager().SetTimer(LowerTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { K2_EndAbility(); }), Seconds, false);
	}
	else
	{
		K2_EndAbility();
	}
}

void UKzGameplayAbility_Block::SetBlocking(bool bBlock)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || bBlocking == bBlock)
	{
		return;
	}

	bBlocking = bBlock;
	if (bBlock)
	{
		ASC->AddLooseGameplayTag(KzTags::Combat::State_Blocking);
	}
	else
	{
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_Blocking);
	}
}

void UKzGameplayAbility_Block::SetParrying(bool bParry)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || bParrying == bParry)
	{
		return;
	}

	bParrying = bParry;
	if (bParry)
	{
		ASC->AddLooseGameplayTag(KzTags::Combat::State_Parrying);
	}
	else
	{
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_Parrying);
	}
}

bool UKzGameplayAbility_Block::IsHeld() const
{
	for (const FGameplayTag& BoundTag : GetBoundInputTags())
	{
		if (IsInputPressed(BoundTag))
		{
			return true;
		}
	}
	return false;
}