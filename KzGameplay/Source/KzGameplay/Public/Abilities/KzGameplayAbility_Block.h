// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "Animation/KzAnimationNotifyState.h"
#include "KzGameplayAbility_Block.generated.h"

class FKzAnimationPlay;
class UKzAbilitySystemComponent;
class UKzAnimationSource;
class UKzInputHandlerComponent;
class UKzItemFragment_Defense;
struct FKzGuardState;

/**
 * Raises a guard while its input is held: State.Blocking, and State.Parrying for the Defense item's Parry Window right after it goes up. Both are its
 * own, since they come and go while it runs, so neither belongs in Activation Owned Tags. A parried hit plays Parry Animation facing the attacker, and
 * its Cancel Windows open the guard: what State.Blocking holds back, such as an attack, may start then, and ends the block. If the parry plays out with
 * the input still held, the guard is back up. Let go, the guard comes down through Lower Animation, or Lower Time without one, and can't be raised
 * again meanwhile, so pressing over and over doesn't parry every time. It also keeps how worn the guard is, against the Guard of the Defense item,
 * which comes back as that item's Guard Recovery says, on the Kz Ability System Component, which replicates it; the item's Wear Parameter shows it.
 * Once broken, it can't be raised again for the item's Broken Time.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Block : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Block();

	/** The Block ability Avatar is running, whose guard the hits it blocks wear down; null without one. */
	static UKzGameplayAbility_Block* FindActive(const AActor* Avatar);

	/** Whether a blocked hit that wears the guard by GuardDamage breaks it, against the defending item's Guard. */
	bool WouldBreak(const UKzItemFragment_Defense& Defense, float GuardDamage) const;

	/** Wears the guard down by a blocked hit. */
	void WearGuard(float GuardDamage);

	/** Breaks the guard, which ends the block: it can't be raised again for the Defense item's Broken Time, with State.GuardBroken, and is whole again after. */
	void BreakGuard(const UKzItemFragment_Defense& Defense);

	/** How worn Holder's guard is now, from 0, whole, to 1, broken, against the Guard of the Defense item it holds; 0 without one. On every machine. */
	static float GetGuardWear(const AActor* Holder);

	/** Puts the guard's wear in the Wear Parameter of each Defense item equipped, and again each frame while it comes back. */
	static void ShowGuardWear(UKzAbilitySystemComponent& ASC);

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/**
	 * Played as the guard comes down once let go, normally Montage (By Query). The guard can't be raised again until it ends or a Cancel Window open to
	 * abilities begins.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Block")
	TObjectPtr<UKzAnimationSource> LowerAnimation;

	/** How long the guard takes to come down when Lower Animation plays nothing, during which it can't be raised again. */
	UPROPERTY(EditDefaultsOnly, Category = "Block")
	FKzAnimTime LowerTime = FKzAnimTime(8.0f, EKzAnimTimeUnit::Frames);

	/**
	 * Played on a parry, facing the attacker and ignoring movement, normally Montage (By Query) with Reaction.Parry and the parried attack's tags in its
	 * context. Its Cancel Windows open the guard.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Parry")
	TObjectPtr<UKzAnimationSource> ParryAnimation;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	UFUNCTION()
	void OnInputReleased(FGameplayTag ReleasedTag);

	UFUNCTION()
	void OnParry(FGameplayEventData Payload);

	void OnParryNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);
	void OnAbilityActivated(UGameplayAbility* Ability);

	/** The parry is over: the guard back up if still held, else coming down. */
	void FinishParry();
	void StopParry(bool bStop);

	/** Lets the guard down, and ends once Lower Animation or Lower Time is over. */
	void Lower();
	void OnLowerNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);

	/** Broken Time is over. */
	void EndBroken();

	/** The guard on the Kz Ability System Component; null without one, when it never wears. */
	const FKzGuardState* GetGuard() const;

	/** Changes the guard and shows it. */
	void EditGuard(TFunctionRef<void(FKzGuardState&)> Edit);

	/** The guard came down: recovery counts from now. */
	void MarkLowered();

	void SetBlocking(bool bBlock);
	void SetParrying(bool bParry);
	bool IsHeld() const;

	TSharedPtr<FKzAnimationPlay> ParryPlay;
	TSharedPtr<FKzAnimationPlay> LowerPlay;

	/** The parry's Cancel Windows open, which leave the guard open. */
	int32 CancelWindows = 0;

	/** Whose movement input the parry ignores, to give it back. */
	TWeakObjectPtr<UKzInputHandlerComponent> IgnoredInput;

	/** From activating until let go. */
	bool bRaised = false;

	bool bBlocking = false;
	bool bParrying = false;

	FTimerHandle ParryTimer;
	FTimerHandle LowerTimer;

	/** Outlives the ability, which the break itself ends. */
	FTimerHandle BrokenTimer;
};