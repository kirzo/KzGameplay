// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "Animation/KzAnimationNotifyState.h"
#include "KzGameplayAbility_Block.generated.h"

class FKzAnimationPlay;
class UKzAnimationSource;
class UKzInputHandlerComponent;

/** How Lower Time counts when Lower Animation plays. */
UENUM()
enum class EKzLowerTimeMode : uint8
{
	/** Lower Time alone keeps the guard down; Lower Animation only shows it coming down. */
	Override,
	/** Lower Time counts once Lower Animation lets the guard go: at a Cancel Window open to abilities, or as it blends out. */
	Additive
};

/**
 * Raises a guard while its input is held: State.Blocking while it is up, and State.GuardLowering from letting it go until it is down. Both are its own,
 * since they come and go while it runs, so neither belongs in Activation Owned Tags. Defense graphs read them, such as a parry for a few frames after
 * either. Reaction.Parry plays Parry Animation facing the attacker, which cuts the guard coming down; Cancelable By may cut it only inside its Cancel
 * Windows, which also open the guard, and what starts then ends the block.
 * If the parry plays out with the input held, the guard is up. Let go, the guard comes down through Lower Animation and Lower Time, as Lower Time Mode
 * says, and can't be raised again meanwhile, nor for what was left of Lower Time when something cut the block, such as an attack, so neither pressing
 * over and over nor attacking in between parries every time. Held while it can't go up, whatever the reason, it goes up as soon as it can.
 * State.GuardBroken ends it and keeps it down.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Block : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Block();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/** Played as the guard comes down once let go, normally Montage (By Query). Raising the guard again cuts what is left of it. */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Block")
	TObjectPtr<UKzAnimationSource> LowerAnimation;

	/** How long the guard can't be raised again once let go: all of it, or after Lower Animation, as Lower Time Mode says. */
	UPROPERTY(EditDefaultsOnly, Category = "Block")
	FKzAnimTime LowerTime = FKzAnimTime(8.0f, EKzAnimTimeUnit::Frames);

	/** Whether Lower Time is all the guard takes to come down or comes after Lower Animation. */
	UPROPERTY(EditDefaultsOnly, Category = "Block", meta = (EditCondition = "LowerAnimation != nullptr", EditConditionHides))
	EKzLowerTimeMode LowerTimeMode = EKzLowerTimeMode::Override;

	/**
	 * Played on a parry, facing the attacker and ignoring movement, normally Montage (By Query) with Reaction.Parry and the parried attack's tags in its
	 * context. Its Cancel Windows open the guard.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Parry")
	TObjectPtr<UKzAnimationSource> ParryAnimation;

	/** Abilities that may cut Parry Animation only inside its Cancel Windows, such as an attack. */
	UPROPERTY(EditDefaultsOnly, Category = "Parry")
	FGameplayTagContainer CancelableBy;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

private:
	UFUNCTION()
	void OnInputReleased(FGameplayTag ReleasedTag);

	UFUNCTION()
	void OnParry(FGameplayEventData Payload);

	UFUNCTION()
	void OnGuardBroken();

	void OnParryNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);
	void OnAbilityActivated(UGameplayAbility* Ability);
	/** Puts the guard up: State.Blocking. */
	void Raise();

	/** The parry is over: the guard back up if still held, else coming down. */
	void FinishParry();
	void StopParry(bool bStop);

	/** Lets the guard down, and ends once Lower Time is over, counted as Lower Time Mode says. */
	void Lower();
	void OnLowerNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);

	/** Ends once Lower Time is over, from now unless it already counts. */
	void StartLowerTime();
	/** Lower Time is over: the guard goes up again if held, else it ends. */
	void FinishLower();
	/** Stops the guard coming down, raised again or parrying. */
	void CutLower();

	UFUNCTION()
	void OnInput(FGameplayTag Tag, bool bPressed);
	/** Tries each frame, as a press would, until it is up or let go. */
	void RaiseWhenAble();

	void SetBlocking(bool bBlock);
	void SetLowering(bool bLower);
	bool IsHeld() const;

	TSharedPtr<FKzAnimationPlay> ParryPlay;
	TSharedPtr<FKzAnimationPlay> LowerPlay;

	/** The parry's Cancel Windows open, which leave the guard open. */
	int32 CancelWindows = 0;

	/** Whose movement input the parry ignores, to give it back. */
	TWeakObjectPtr<UKzInputHandlerComponent> IgnoredInput;

	/** From raising the guard until let go. */
	bool bRaised = false;
	/** Lower Time is over. */
	bool bLowered = false;

	/** World time until the guard may be raised again, after something cut the block before Lower Time was over. */
	double LockedUntil = 0.0;

	bool bBlocking = false;
	bool bLowering = false;

	FTimerHandle LowerTimer;

	/** On the ability system, since it runs while the ability is not active. */
	FTimerHandle RaiseTimer;
};