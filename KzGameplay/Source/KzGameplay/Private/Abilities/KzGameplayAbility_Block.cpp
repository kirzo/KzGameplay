// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Block.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayTag.h"
#include "Abilities/Tasks/AbilityTask_WaitInputTag.h"
#include "AbilitySystemComponent.h"
#include "Animation/KzAnimationSource.h"
#include "Combat/KzCombatNotifies.h"
#include "Combat/KzCombatTags.h"
#include "Engine/World.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "TimerManager.h"

UKzGameplayAbility_Block::UKzGameplayAbility_Block()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	ActivationBlockedTags.AddTag(KzTags::Combat::State_Dead);
}

bool UKzGameplayAbility_Block::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
	{
		return false;
	}
	// GAS asks the instance, which keeps the lock
	const UWorld* World = ActorInfo && ActorInfo->AvatarActor.IsValid() ? ActorInfo->AvatarActor->GetWorld() : nullptr;
	if (World && World->GetTimeSeconds() < LockedUntil)
	{
		return false;
	}
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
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

	Raise();

	UAbilityTask_WaitInputTag* Release = UAbilityTask_WaitInputTag::WaitInputTag(this, FGameplayTagContainer());
	Release->OnReleased.AddDynamic(this, &UKzGameplayAbility_Block::OnInputReleased);
	Release->ReadyForActivation();

	UAbilityTask_WaitGameplayEvent* Parry = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, KzTags::Combat::Reaction_Parry);
	Parry->EventReceived.AddDynamic(this, &UKzGameplayAbility_Block::OnParry);
	Parry->ReadyForActivation();

	UAbilityTask_WaitGameplayTagAdded* Broken = UAbilityTask_WaitGameplayTagAdded::WaitGameplayTagAdd(this, KzTags::Combat::State_GuardBroken);
	Broken->Added.AddDynamic(this, &UKzGameplayAbility_Block::OnGuardBroken);
	Broken->ReadyForActivation();
}

void UKzGameplayAbility_Block::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (UWorld* World = Avatar ? Avatar->GetWorld() : nullptr)
	{
		// Cut before Lower Time was over, such as by an attack: what is left of it still keeps the guard down
		FTimerManager& Timers = World->GetTimerManager();
		if (!bLowered && (bRaised || ParryPlay || LowerPlay || Timers.IsTimerActive(LowerTimer)))
		{
			const float Left = Timers.IsTimerActive(LowerTimer) ? Timers.GetTimerRemaining(LowerTimer) : LowerTime.ToSeconds(nullptr);
			LockedUntil = World->GetTimeSeconds() + Left;
		}
		Timers.ClearTimer(LowerTimer);
	}
	bRaised = false;

	if (LowerPlay)
	{
		LowerPlay->OnNotify.RemoveAll(this);
		LowerPlay->OnBlendOut.RemoveAll(this);
		LowerPlay->OnEnded.RemoveAll(this);
		// Otherwise kept while it plays on, for raising the guard again to cut it
		if (bWasCancelled)
		{
			LowerPlay->Stop(0.2f);
			LowerPlay.Reset();
		}
	}
	StopParry(bWasCancelled);
	SetBlocking(false);
	SetLowering(false);

	// Cut, broken or hit with the input still held: it goes up again once it can
	if (IsHeld())
	{
		RaiseWhenAble();
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UKzGameplayAbility_Block::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnAvatarSet(ActorInfo, Spec);

	// A press while it can't go up, such as during a hit, waits for it
	if (UKzAbilitySystemComponent* ASC = ActorInfo ? Cast<UKzAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr)
	{
		ASC->OnAbilityInputTag.AddUniqueDynamic(this, &UKzGameplayAbility_Block::OnInput);
	}
}

void UKzGameplayAbility_Block::OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	if (UKzAbilitySystemComponent* ASC = ActorInfo ? Cast<UKzAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr)
	{
		ASC->OnAbilityInputTag.RemoveDynamic(this, &UKzGameplayAbility_Block::OnInput);
	}
	Super::OnRemoveAbility(ActorInfo, Spec);
}

void UKzGameplayAbility_Block::OnInputReleased(FGameplayTag ReleasedTag)
{
	// A parry plays out first
	if (!bRaised || ParryPlay)
	{
		return;
	}

	Lower();
}

void UKzGameplayAbility_Block::OnParry(FGameplayEventData Payload)
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	if (!Avatar || !ActorInfo || ParryPlay)
	{
		return;
	}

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
	CutLower();
	CancelWindows = 0;
	SetCancelBlocked(CancelableBy, true);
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

void UKzGameplayAbility_Block::OnGuardBroken()
{
	K2_CancelAbility();
}

void UKzGameplayAbility_Block::OnParryNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration)
{
	const UKzAnimNotifyState_CancelWindow* Window = Cast<UKzAnimNotifyState_CancelWindow>(Notify);
	if (!Window || !Window->bAbilities)
	{
		return;
	}

	CancelWindows = FMath::Max(CancelWindows + (bBegin ? 1 : -1), 0);
	SetBlocking(CancelWindows == 0 && bRaised && IsHeld());
	SetCancelBlocked(CancelableBy, CancelWindows == 0);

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
	if (!IsHeld())
	{
		Lower();
	}
	else if (bRaised)
	{
		SetBlocking(true);
	}
	else
	{
		// Parried as it came down, and held again
		Raise();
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
	SetCancelBlocked(CancelableBy, false);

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
	// Lower Time counts from here, though the animation plays on
	const UKzAnimNotifyState_CancelWindow* Window = Cast<UKzAnimNotifyState_CancelWindow>(Notify);
	if (bBegin && Window && Window->bAbilities)
	{
		StartLowerTime();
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
	SetBlocking(false);
	SetLowering(true);

	FKzAnimationContext Context;
	Context.Mesh = GetCurrentActorInfo() ? GetCurrentActorInfo()->SkeletalMeshComponent.Get() : nullptr;
	Context.User = Avatar;
	LowerPlay = LowerAnimation ? LowerAnimation->Play(Context) : nullptr;
	if (LowerPlay && LowerTimeMode == EKzLowerTimeMode::Additive)
	{
		LowerPlay->OnNotify.AddUObject(this, &UKzGameplayAbility_Block::OnLowerNotify);
		LowerPlay->OnBlendOut.AddWeakLambda(this, [this]() { StartLowerTime(); });
		LowerPlay->OnEnded.AddWeakLambda(this, [this](bool) { StartLowerTime(); });
		return;
	}
	StartLowerTime();
}

void UKzGameplayAbility_Block::StartLowerTime()
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (bLowered || (World && World->GetTimerManager().IsTimerActive(LowerTimer)))
	{
		return;
	}

	const float Seconds = LowerTime.ToSeconds(nullptr);
	if (World && Seconds > 0.0f)
	{
		World->GetTimerManager().SetTimer(LowerTimer, FTimerDelegate::CreateUObject(this, &UKzGameplayAbility_Block::FinishLower), Seconds, false);
	}
	else
	{
		FinishLower();
	}
}

void UKzGameplayAbility_Block::FinishLower()
{
	bLowered = true;
	if (IsHeld())
	{
		// Pressed again while it came down
		Raise();
	}
	else
	{
		K2_EndAbility();
	}
}

void UKzGameplayAbility_Block::CutLower()
{
	if (LowerPlay)
	{
		LowerPlay->OnNotify.RemoveAll(this);
		LowerPlay->OnBlendOut.RemoveAll(this);
		LowerPlay->OnEnded.RemoveAll(this);
		LowerPlay->Stop(0.1f);
		LowerPlay.Reset();
	}
	if (const AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		Avatar->GetWorldTimerManager().ClearTimer(LowerTimer);
	}
	bLowered = false;
	SetLowering(false);
}

void UKzGameplayAbility_Block::OnInput(FGameplayTag Tag, bool bPressed)
{
	if (bPressed && !IsActive() && GetBoundInputTags().HasTagExact(Tag))
	{
		RaiseWhenAble();
	}
}

void UKzGameplayAbility_Block::RaiseWhenAble()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	UWorld* World = ASC ? ASC->GetWorld() : nullptr;
	if (!World || World->GetTimerManager().TimerExists(RaiseTimer))
	{
		return;
	}

	// Next frame, after the press itself tried; on the ability system, since ending an ability clears every timer bound to it
	const TWeakObjectPtr<UKzGameplayAbility_Block> WeakThis(this);
	RaiseTimer = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(ASC, [WeakThis]()
	{
		UKzGameplayAbility_Block* Block = WeakThis.Get();
		UAbilitySystemComponent* Owner = Block ? Block->GetAbilitySystemComponentFromActorInfo() : nullptr;
		if (!Owner || Block->IsActive() || !Block->IsHeld())
		{
			return;
		}

		// As a press now: what is running still has its say, such as an attack outside its Cancel Windows
		Block->RaiseTimer.Invalidate();
		if (!Owner->TryActivateAbility(Block->GetCurrentAbilitySpecHandle()))
		{
			Block->RaiseWhenAble();
		}
	}));
}

void UKzGameplayAbility_Block::Raise()
{
	CutLower();
	bRaised = true;
	SetBlocking(true);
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

void UKzGameplayAbility_Block::SetLowering(bool bLower)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || bLowering == bLower)
	{
		return;
	}

	bLowering = bLower;
	if (bLower)
	{
		ASC->AddLooseGameplayTag(KzTags::Combat::State_GuardLowering);
	}
	else
	{
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_GuardLowering);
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