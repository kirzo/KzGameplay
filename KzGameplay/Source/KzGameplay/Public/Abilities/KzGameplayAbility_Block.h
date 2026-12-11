// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "Animation/KzAnimationNotifyState.h"
#include "KzGameplayAbility_Block.generated.h"

class FKzAnimationPlay;
class UKzAnimationSource;
class UKzInputHandlerComponent;
class UKzItemFragment_Defense;

/**
 * Raises a guard while its input is held: State.Blocking, and State.Parrying for the Parry Window right after it goes up. Both are its own, since they
 * come and go while it runs, so neither belongs in Activation Owned Tags. A parried hit plays Parry Animation facing the attacker, and its Cancel
 * Windows open the guard: what State.Blocking holds back, such as an attack, may start then, and ends the block. If the parry plays out with the input
 * still held, the guard is back up. Let go, the guard takes Lower Time to come down and can't be raised again meanwhile, so pressing over and over
 * doesn't parry every time. It also keeps how worn the guard is, against the Guard of the Defense item, which comes back as that item's Guard Recovery
 * says.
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

	/** Wears the guard all the way through, as it breaks. */
	void BreakGuard(const UKzItemFragment_Defense& Defense);

protected:
	/** How long after the guard goes up a hit within the Defense item's Parry Angle is parried rather than blocked. Zero never parries. */
	UPROPERTY(EditDefaultsOnly, Category = "Block")
	FKzAnimTime ParryWindow = FKzAnimTime(6.0f, EKzAnimTimeUnit::Frames);

	/** How long the guard takes to come down once let go, during which it can't be raised again. */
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

	/** Lets the guard down, and ends once Lower Time has passed. */
	void Lower();

	void SetBlocking(bool bBlock);
	void SetParrying(bool bParry);
	bool IsHeld() const;

	TSharedPtr<FKzAnimationPlay> ParryPlay;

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

	/** How much blocked hits have worn the guard, against the Defense item's Guard. */
	float GuardWear = 0.0f;

	/** World time the guard last came down, which Over Time recovery counts from. */
	double LoweredAt = 0.0;
};