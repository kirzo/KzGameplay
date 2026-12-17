// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzEffectApplication.h"
#include "Abilities/KzGameplayAbility.h"
#include "Animation/KzAnimationNotifyState.h"
#include "KzGameplayAbility_Block.generated.h"

class FKzAnimationPlay;
class UGameplayEffect;
class UKzAbilitySystemComponent;
class UKzAnimationSource;
class UKzInputHandlerComponent;
class UKzItemFragment_Defense;
struct FKzGuardInfo;
struct FKzGuardState;

/** How Lower Time counts when Lower Animation plays. */
UENUM()
enum class EKzLowerTimeMode : uint8
{
	/** Lower Time alone keeps the guard down; Lower Animation only shows it coming down. */
	Override,
	/** Lower Time counts once Lower Animation lets the guard go: at a Cancel Window open to abilities, or as it blends out. */
	Additive
};

/** When the Block ability opens the Defense item's Parry Window. */
UENUM()
enum class EKzParryOn : uint8
{
	/** As the guard is let go. It is already down, so a hit outside Parry Angle gets in. */
	Release,
	/** As the guard goes up, which blocks meanwhile. */
	Raise
};

/**
 * Raises a guard while its input is held: State.Blocking, and State.Parrying for the Defense item's Parry Window, from when Parry On says. Both are its
 * own, since they come and go while it runs, so neither belongs in Activation Owned Tags. A parried hit applies Parry Effect and plays Parry Animation
 * facing the attacker, which cuts the guard coming down; Cancelable By may cut it only inside its Cancel Windows, which also open the guard, and what
 * starts then ends the block. The attacker, and whoever is within Parry Radius, get Parried Effects and Reaction.Parried.
 * If the parry plays out with the input held, the guard is up. Let go, the guard comes down through Lower Animation and Lower Time, as Lower Time Mode
 * says, and can't be raised again meanwhile, nor for what was left of Lower Time when something cut the block, such as an attack, so neither pressing
 * over and over nor attacking in between parries every time. Held while it can't go up, whatever the reason, it goes up as soon as it can. It also keeps
 * how worn the guard is, against the Guard of the Defense item, which comes back as that item's Guard Recovery says, on the Kz Ability System Component,
 * which replicates it; the item's Wear Parameter shows it.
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

	float GetParryRadius() const { return ParryRadius; }
	const TArray<FKzEffectApplication>& GetParriedEffects() const { return ParriedEffects; }

	/** Whether a blocked hit that wears the guard by GuardDamage breaks it, against the defending item's Guard. */
	bool WouldBreak(const UKzItemFragment_Defense& Defense, float GuardDamage) const;

	/** Wears the guard down by a blocked hit. */
	void WearGuard(float GuardDamage);

	/** Breaks the guard, which ends the block: it can't be raised again for the Defense item's Broken Time, with State.GuardBroken, and is whole again after. */
	void BreakGuard(const UKzItemFragment_Defense& Defense);

	/** How worn Holder's guard is now, from 0, whole, to 1, broken, against the Guard of the Defense item it holds; 0 without one. On every machine. */
	static float GetGuardWear(const AActor* Holder);

	/** How Holder's guard stands now, on any machine; empty without a Defense item whose guard wears. */
	static FKzGuardInfo GetGuard(const AActor* Holder);

	/** Puts the guard's wear in the Wear Parameter of each Defense item equipped, and again each frame while it comes back. */
	static void ShowGuardWear(UKzAbilitySystemComponent& ASC);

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

	/** When the Defense item's Parry Window opens: as the guard is let go, or as it goes up. */
	UPROPERTY(EditDefaultsOnly, Category = "Parry")
	EKzParryOn ParryOn = EKzParryOn::Release;

	/**
	 * Played on a parry, facing the attacker and ignoring movement, normally Montage (By Query) with Reaction.Parry and the parried attack's tags in its
	 * context. Its Cancel Windows open the guard.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Parry")
	TObjectPtr<UKzAnimationSource> ParryAnimation;

	/** Abilities that may cut Parry Animation only inside its Cancel Windows, such as an attack. */
	UPROPERTY(EditDefaultsOnly, Category = "Parry")
	FGameplayTagContainer CancelableBy;

	/** Applied to the avatar on a parry, with or without Parry Animation, such as State.Invulnerable for a while. */
	UPROPERTY(EditDefaultsOnly, Category = "Parry")
	TSubclassOf<UGameplayEffect> ParryEffect;

	/**
	 * How far around the avatar a parry also reaches, in front or behind: whoever a hit could reach there is parried as the attacker is, without its
	 * attack's tags. Zero parries the attacker alone.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Parry", meta = (ClampMin = "0", Units = "Centimeters"))
	float ParryRadius = 0.0f;

	/** Applied by the avatar to each one it parries before its Reaction.Parried, such as one that removes what would keep it from reacting. */
	UPROPERTY(EditDefaultsOnly, Category = "Parry")
	TArray<FKzEffectApplication> ParriedEffects;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

private:
	UFUNCTION()
	void OnInputReleased(FGameplayTag ReleasedTag);

	UFUNCTION()
	void OnParry(FGameplayEventData Payload);

	void OnParryNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);
	void OnAbilityActivated(UGameplayAbility* Ability);
	/** Puts the guard up: State.Blocking, and the parry if it opens on raising. */
	void Raise();
	/** State.Parrying for the held Defense item's Parry Window. */
	void OpenParry();
	void CloseParry();

	/** The parry is over: the guard back up if still held, else coming down. */
	void FinishParry();
	void StopParry(bool bStop);

	/** Lets the guard down, and ends once Lower Time is over, counted as Lower Time Mode says. */
	void Lower();
	void OnLowerNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);

	/** Ends once Lower Time is over, from now unless it already counts. */
	void StartLowerTime();
	/** Lower Time is over: the guard goes up again if held, else ends once the parry window is closed. */
	void FinishLower();
	/** Stops the guard coming down, raised again or parrying. */
	void CutLower();

	UFUNCTION()
	void OnInput(FGameplayTag Tag, bool bPressed);
	/** Tries each frame, as a press would, until it is up or let go. */
	void RaiseWhenAble();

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

	/** From raising the guard until let go. */
	bool bRaised = false;
	/** Lower Time is over, while a parry window keeps it running. */
	bool bLowered = false;

	/** World time until the guard may be raised again, after something cut the block before Lower Time was over. */
	double LockedUntil = 0.0;

	bool bBlocking = false;
	bool bParrying = false;

	FTimerHandle ParryTimer;
	FTimerHandle LowerTimer;

	/** On the ability system, since it runs while the ability is not active. */
	FTimerHandle RaiseTimer;

	/** Outlives the ability, which the break itself ends. */
	FTimerHandle BrokenTimer;
};