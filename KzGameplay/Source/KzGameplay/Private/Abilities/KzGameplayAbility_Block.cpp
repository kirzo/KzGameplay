// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Block.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitInputTag.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/KzAnimationSource.h"
#include "Combat/KzCombatDebug.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatNotifies.h"
#include "Combat/KzCombatTags.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Equipment/KzEquipmentComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayEffect.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "Items/Fragments/KzItemFragment_Defense.h"
#include "Items/KzItemDefinition.h"
#include "TimerManager.h"

namespace
{
	/** The server's world time on any machine, which the guard's times are in. */
	double GetGuardTime(const UWorld& World)
	{
		const AGameStateBase* GameState = World.GetGameState();
		return GameState ? GameState->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
	}

	/** How much has come back at Now since the guard came down, by the item's recovery, before taking it off the wear. */
	double GetRecovered(const FKzGuardState& Guard, const UKzItemFragment_Defense& Defense, double Now)
	{
		if (Guard.bBroken || Guard.bRaised || Defense.GuardRecovery != EKzGuardRecovery::OverTime)
		{
			return 0.0;
		}
		return Defense.RecoveryRate * FMath::Max(Now - Guard.LoweredAt - Defense.RecoveryDelay, 0.0);
	}

	/** Wear as it stands at Now, by the item's recovery: fully worn while broken. */
	float GetCurrentWear(const FKzGuardState& Guard, const UKzItemFragment_Defense& Defense, double Now)
	{
		if (Guard.bBroken)
		{
			return Defense.Guard;
		}
		const double Recovered = GetRecovered(Guard, Defense, Now);
		return FMath::Max(Guard.Wear - static_cast<float>(Defense.bWholeUnits ? FMath::FloorToDouble(Recovered) : Recovered), 0.0f);
	}

	/** Each equipped item that defends, put away or not. */
	void ForEachDefenseItem(const AActor& Holder, TFunctionRef<void(const UKzItemFragment_Defense&, const FKzItemInstance&)> Visit)
	{
		const UKzEquipmentComponent* Equipment = Holder.FindComponentByClass<UKzEquipmentComponent>();
		if (!Equipment)
		{
			return;
		}

		for (const FEquippedSlot& Slot : Equipment->GetSlots())
		{
			const UKzItemDefinition* Item = Slot.Instance.IsValid() ? Slot.Instance.ItemDef.Get() : nullptr;
			if (const UKzItemFragment_Defense* Defense = Item ? Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr)
			{
				Visit(*Defense, Slot.Instance);
			}
		}
	}

	/** On the item's own meshes: its actor's, or the one spawned for it on the holder. */
	void SetMaterialParameter(const FKzItemInstance& Instance, FName Parameter, float Value)
	{
		if (Instance.SpawnedActor)
		{
			Instance.SpawnedActor->ForEachComponent<UMeshComponent>(false, [Parameter, Value](UMeshComponent* Mesh)
			{
				Mesh->SetScalarParameterValueOnMaterials(Parameter, Value);
			});
		}
		else if (Instance.SpawnedComponent)
		{
			Instance.SpawnedComponent->SetScalarParameterValueOnMaterials(Parameter, Value);
		}
	}
}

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
	const FKzGuardState* Guard = GetGuard();
	return Defense.Guard > 0.0f && Guard && Guard->Wear + GuardDamage >= Defense.Guard;
}

void UKzGameplayAbility_Block::WearGuard(float GuardDamage)
{
	EditGuard([GuardDamage](FKzGuardState& Guard) { Guard.Wear += FMath::Max(GuardDamage, 0.0f); });
}

void UKzGameplayAbility_Block::BreakGuard(const UKzItemFragment_Defense& Defense)
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const bool bLock = World && ASC && Defense.BrokenTime > 0.0f;
	const double Now = World ? GetGuardTime(*World) : 0.0;

	// Whole again by the time it can be raised, and fully worn until then
	EditGuard([bLock, Now](FKzGuardState& Guard)
	{
		Guard.Wear = 0.0f;
		if (bLock)
		{
			Guard.bBroken = true;
			Guard.BrokenAt = Now;
		}
	});

	if (bLock)
	{
		if (!ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
		{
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
	// The loose tag is the server's; a client knows from the replicated guard
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const UKzAbilitySystemComponent* KzASC = Cast<UKzAbilitySystemComponent>(ASC);
	if ((ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken)) || (KzASC && KzASC->GuardState.bBroken))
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

void UKzGameplayAbility_Block::EndBroken()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!ASC || !Avatar)
	{
		return;
	}

	if (ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
	{
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_GuardBroken);
	}
	EditGuard([](FKzGuardState& Guard) { Guard.bBroken = false; });

	ForEachDefenseItem(*Avatar, [ASC](const UKzItemFragment_Defense& Defense, const FKzItemInstance& Instance)
	{
		if (Defense.GuardRestoredCue.IsValid())
		{
			// No location: it spawns at the item, as the other defense cues do
			FGameplayCueParameters Parameters;
			Parameters.TargetAttachComponent = Instance.SpawnedActor ? Instance.SpawnedActor->GetRootComponent() : Instance.SpawnedComponent.Get();
			ASC->ExecuteGameplayCue(Defense.GuardRestoredCue, Parameters);
		}
	});
}

float UKzGameplayAbility_Block::GetGuardWear(const AActor* Holder)
{
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Holder));
	const UKzItemFragment_Defense* Defense = Holder ? UKzCombatLibrary::FindHeldDefense(*Holder) : nullptr;
	const UWorld* World = Holder ? Holder->GetWorld() : nullptr;
	if (!ASC || !Defense || !World || Defense->Guard <= 0.0f)
	{
		return 0.0f;
	}
	return FMath::Clamp(GetCurrentWear(ASC->GuardState, *Defense, GetGuardTime(*World)) / Defense->Guard, 0.0f, 1.0f);
}

FKzGuardInfo UKzGameplayAbility_Block::GetGuard(const AActor* Holder)
{
	FKzGuardInfo Info;
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Holder));
	const UKzItemFragment_Defense* Defense = Holder ? UKzCombatLibrary::FindHeldDefense(*Holder) : nullptr;
	const UWorld* World = Holder ? Holder->GetWorld() : nullptr;
	if (!ASC || !Defense || !World || Defense->Guard <= 0.0f)
	{
		return Info;
	}

	const FKzGuardState& Guard = ASC->GuardState;
	const double Now = GetGuardTime(*World);
	Info.Points = FMath::CeilToInt(Defense->Guard);
	Info.Remaining = FMath::Clamp(Defense->Guard - GetCurrentWear(Guard, *Defense, Now), 0.0f, Defense->Guard);
	Info.bRaised = Guard.bRaised;
	Info.bBroken = Guard.bBroken;
	if (Guard.bBroken)
	{
		Info.BrokenProgress = Defense->BrokenTime > 0.0f ? FMath::Clamp(static_cast<float>((Now - Guard.BrokenAt) / Defense->BrokenTime), 0.0f, 1.0f) : 1.0f;
	}
	else if (Defense->bWholeUnits && Info.Remaining < Defense->Guard)
	{
		Info.Next = static_cast<float>(FMath::Frac(GetRecovered(Guard, *Defense, Now)));
	}
	return Info;
}

void UKzGameplayAbility_Block::ShowGuardWear(UKzAbilitySystemComponent& ASC)
{
	const AActor* Avatar = ASC.GetAvatarActor();
	UWorld* World = ASC.GetWorld();
	if (!Avatar || !World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const double Now = GetGuardTime(*World);
	const FKzGuardState& Guard = ASC.GuardState;
	bool bComingBack = false;
	ForEachDefenseItem(*Avatar, [&](const UKzItemFragment_Defense& Defense, const FKzItemInstance& Instance)
	{
		if (Defense.WearParameter.IsNone() || Defense.Guard <= 0.0f)
		{
			return;
		}
		const float Wear = GetCurrentWear(Guard, Defense, Now);
		SetMaterialParameter(Instance, Defense.WearParameter, FMath::Clamp(Wear / Defense.Guard, 0.0f, 1.0f));
		bComingBack |= Wear > 0.0f && !Guard.bRaised && !Guard.bBroken && Defense.GuardRecovery == EKzGuardRecovery::OverTime;
	});

	FTimerManager& Timers = World->GetTimerManager();
	Timers.ClearTimer(ASC.GuardWearTimer);
	if (bComingBack)
	{
		UKzAbilitySystemComponent* Owner = &ASC;
		ASC.GuardWearTimer = Timers.SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Owner, [Owner]() { ShowGuardWear(*Owner); }));
	}
}

const FKzGuardState* UKzGameplayAbility_Block::GetGuard() const
{
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo());
	return ASC ? &ASC->GuardState : nullptr;
}

void UKzGameplayAbility_Block::EditGuard(TFunctionRef<void(FKzGuardState&)> Edit)
{
	if (UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()))
	{
		Edit(ASC->GuardState);
		ShowGuardWear(*ASC);
	}
}

void UKzGameplayAbility_Block::MarkLowered()
{
	bRaised = false;

	const AActor* Avatar = GetAvatarActorFromActorInfo();
	const UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	const double Now = World ? GetGuardTime(*World) : 0.0;
	EditGuard([Now](FKzGuardState& Guard)
	{
		Guard.bRaised = false;
		Guard.LoweredAt = Now;
	});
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
		Timers.ClearTimer(ParryTimer);
		Timers.ClearTimer(LowerTimer);
	}
	if (bRaised)
	{
		MarkLowered();
	}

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
	SetParrying(false);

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

	// Before lowering, which ends at once without Lower Time unless a parry window is open
	if (ParryOn == EKzParryOn::Release)
	{
		OpenParry();
	}
	else
	{
		CloseParry();
	}
	Lower();
}

void UKzGameplayAbility_Block::OnParry(FGameplayEventData Payload)
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	if (!Avatar || !ActorInfo || !bParrying || ParryPlay)
	{
		return;
	}

	// One parry for each window
	CloseParry();

	if (ParryEffect)
	{
		BP_ApplyGameplayEffectToOwner(ParryEffect);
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
		// The guard comes down as it was, and may have been waiting for the window
		if (bLowered)
		{
			K2_EndAbility();
		}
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

	MarkLowered();
	SetBlocking(false);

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
	else if (!bParrying)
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
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	const UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	// What came back of the guard while it was down
	const UKzItemFragment_Defense* Defense = UKzCombatLibrary::FindHeldDefense(*Avatar);
	const double Now = GetGuardTime(*World);
	EditGuard([Defense, Now](FKzGuardState& Guard)
	{
		Guard.Wear = Defense && Defense->GuardRecovery == EKzGuardRecovery::OverTime ? GetCurrentWear(Guard, *Defense, Now) : 0.0f;
		Guard.bRaised = true;
	});

	CutLower();
	bRaised = true;
	SetBlocking(true);
	if (ParryOn == EKzParryOn::Raise)
	{
		OpenParry();
	}
}

void UKzGameplayAbility_Block::OpenParry()
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const UKzItemFragment_Defense* Defense = Avatar ? UKzCombatLibrary::FindHeldDefense(*Avatar) : nullptr;
	const float Seconds = Defense && Defense->ParryAngle > 0.0f ? Defense->ParryWindow.ToSeconds(nullptr) : 0.0f;
	if (Seconds <= 0.0f)
	{
		return;
	}

	SetParrying(true);
#if WITH_GAMEPLAY_DEBUGGER
	KzCombatDebug::ParryOpened(*Avatar, ParryOn == EKzParryOn::Release, Seconds);
#endif
	Avatar->GetWorldTimerManager().SetTimer(ParryTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetParrying(false);
		if (bLowered)
		{
			K2_EndAbility();
		}
	}), Seconds, false);
}

void UKzGameplayAbility_Block::CloseParry()
{
	SetParrying(false);
	if (const AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		Avatar->GetWorldTimerManager().ClearTimer(ParryTimer);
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
#if WITH_GAMEPLAY_DEBUGGER
		if (const AActor* Avatar = GetAvatarActorFromActorInfo())
		{
			KzCombatDebug::ParryClosed(*Avatar);
		}
#endif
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