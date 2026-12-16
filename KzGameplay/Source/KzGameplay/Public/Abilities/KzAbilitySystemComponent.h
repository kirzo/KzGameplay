// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "Engine/TimerHandle.h"
#include "KzAbilitySystemComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzAbilityInputTagSignature, FGameplayTag, InputTag, bool, bPressed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzGameplayEventSignature, const FGameplayTag&, Tag, FGameplayEventData, EventData);

/** How worn the guard of the Block ability is, against the Guard of the Defense item. */
USTRUCT()
struct KZGAMEPLAY_API FKzGuardState
{
	GENERATED_BODY()

	/** As it stood when the guard came down, or now while it is up. */
	UPROPERTY()
	float Wear = 0.0f;

	/** Server world time the guard came down, which recovery counts from. */
	UPROPERTY()
	double LoweredAt = 0.0;

	/** Nothing comes back while it is up. */
	UPROPERTY()
	bool bRaised = false;

	/** Fully worn, and nothing comes back, until Broken Time is over. */
	UPROPERTY()
	bool bBroken = false;

	/** Server world time the guard broke, which Broken Time counts from. */
	UPROPERTY()
	double BrokenAt = 0.0;
};

/**
 * Custom Ability System Component for KzGameplay.
 * Handles Input Tag routing, custom ability cancellation triggers, and global gameplay events.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UKzAbilitySystemComponent();

	/** Fired whenever a gameplay event is handled by this ASC. Useful for UI or generic listeners. */
	UPROPERTY(BlueprintAssignable, Category = "GAS|Events")
	FKzGameplayEventSignature OnGameplayEvent;

	/**
	 * Fired for every bound input, carrying which one it was. Ability tasks listen here instead of the
	 * engine's generic InputPressed event, which has no room for a tag and so cannot tell them apart.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Abilities|Input")
	FKzAbilityInputTagSignature OnAbilityInputTag;

	/** Whether an input is being held right now. Answers per tag, which a spec's single flag cannot. */
	UFUNCTION(BlueprintPure, Category = "Abilities|Input")
	bool IsInputTagPressed(FGameplayTag InputTag) const { return PressedInputTags.Contains(InputTag); }

	/** Routes a pressed input tag to the relevant abilities. */
	UFUNCTION(BlueprintCallable, Category = "GAS|Input")
	void AbilityInputTagPressed(const FGameplayTag& InputTag);

	/** Routes a released input tag to the relevant abilities. */
	UFUNCTION(BlueprintCallable, Category = "GAS|Input")
	void AbilityInputTagReleased(const FGameplayTag& InputTag);

	/**
	 * Tries again the last press whose abilities were all blocked, if it came no longer than Buffer ago in the avatar's own time; it is used up
	 * either way. A Cancel Window calls it as it opens, so a press a moment early still cuts.
	 */
	void ReplayKeptInput(float Buffer);

	/**
	 * The dynamic asset tags of the effect being applied to it right now, such as a combo hit's Attack Tags and Reaction on its damage, so whatever its
	 * attributes set off meanwhile, such as a death, knows what caused it. Empty outside an application.
	 */
	FGameplayTagContainer GetApplyingEffectTags() const;

	/** The Block ability's guard: here so it outlives the ability, and replicated so every machine shows it. */
	UPROPERTY(ReplicatedUsing = OnRep_GuardState)
	FKzGuardState GuardState;

	/** Shows the guard's wear again each frame it comes back. */
	FTimerHandle GuardWearTimer;

	/** A Super Armor Window opens: State.SuperArmor until it closes or breaks. */
	void OpenSuperArmor(const UObject* Window, float Poise, float DamageMultiplier);
	void CloseSuperArmor(const UObject* Window);

	/**
	 * The share of a combo hit's damage the owner takes under its latest unbroken Super Armor Window. Enough of it breaks every open one, and with them
	 * the State.SuperArmor they gave, before the hit's reaction goes out.
	 */
	float TakeSuperArmorHit(float Damage);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool GetShouldTick() const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void NotifyAbilityActivated(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability) override;
	virtual FActiveGameplayEffectHandle ApplyGameplayEffectSpecToSelf(const FGameplayEffectSpec& GameplayEffect, FPredictionKey PredictionKey = FPredictionKey()) override;

protected:
	virtual void OnGiveAbility(FGameplayAbilitySpec& AbilitySpec) override;
	virtual void OnRemoveAbility(FGameplayAbilitySpec& AbilitySpec) override;
	virtual int32 HandleGameplayEvent(FGameplayTag EventTag, const FGameplayEventData* Payload) override;

	/** Inputs currently held, tracked here because it is where both press and release arrive. */
	TSet<FGameplayTag> PressedInputTags;

	/** Abilities that should be cancelled when a specific gameplay event is fired. */
	TMap<FGameplayTag, TArray<FGameplayAbilitySpecHandle>> GameplayEventCancelledAbilities;

	/** Abilities that should be cancelled when a specific tag is added to this ASC. */
	TMap<FGameplayTag, TArray<FGameplayAbilitySpecHandle>> OwnedTagCancelledAbilities;

	/** Active delegate handles for our tag cancellation listeners. */
	TMap<FGameplayTag, FDelegateHandle> CancelTagDelegateHandles;

	/** Callback executed when a tag that might cancel an ability changes. */
	virtual void CancelTagChanged(const FGameplayTag Tag, int32 NewCount);

private:
	friend class FKzInputDebuggerCategory;

	UFUNCTION()
	void OnRep_GuardState();

	/** Activates what the input activates, by its own spec or by event. True if anything did; OutTried, if anything tried. */
	bool ActivateFromInput(const FGameplayTag& InputTag, bool& bOutTried);

	/** Keeps a press for ReplayKeptInput, or lets it go with none, ticking only while one is kept. */
	void KeepInput(const FGameplayTag& InputTag);

	FGameplayTag KeptInput;

	/** How long ago it was pressed, in the avatar's own time. */
	float KeptAge = 0.0f;

	const FGameplayEffectSpec* ApplyingSpec = nullptr;

	struct FSuperArmor
	{
		const UObject* Window = nullptr;
		float Poise = 0.0f;
		float DamageMultiplier = 1.0f;
		bool bBroken = false;
	};

	/** Open Super Armor Windows, oldest first: a montage blending out can still hold one as the next opens. */
	TArray<FSuperArmor> SuperArmors;
};