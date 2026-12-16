// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "KzGameplayAbility_HitReaction.generated.h"

class FKzAnimationPlay;
class UGameplayEffect;
class UKzAnimationSource;
class UKzReactionDirections;

/**
 * How the avatar takes a hit, triggered by the Reaction events combo hits send. Its animation, normally By Query, has the reaction, the hit's
 * attack tags (Attack.GuardBreak…) and the side the blow comes in from (one of Directions) in its context. As it starts, the avatar turns for the blow
 * to come in squarely from that side, and a Knockback Window in the animation pushes it the way the blow travels. A new hit restarts it;
 * State.SuperArmor and State.Dead block it. A Reaction Directions asset as its Source Object overrides the Direction values for that character.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_HitReaction : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_HitReaction();

	/** The push of the reaction the avatar is playing: which way along the ground, and the hit's Knockback. False when it is not reacting. */
	static bool FindKnockback(const AActor* Avatar, FVector& OutDirection, float& OutScale);

protected:
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Reaction")
	TObjectPtr<UKzAnimationSource> Animation;

	/**
	 * Applied by reaction, such as a stun for Reaction.Parried; a reaction without an entry takes its closest parent's. It gets the hit's Set By Caller
	 * values, its Hit Window's Reaction Magnitudes, such as Data.Duration for how long it lasts.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Reaction", meta = (Categories = "Reaction", ForceInlineRow))
	TMap<FGameplayTag, TSubclassOf<UGameplayEffect>> Effects;

	/** Reactions it leaves to other abilities, and their children: Reaction.Parry by default, which the Block ability plays. */
	UPROPERTY(EditDefaultsOnly, Category = "Reaction", meta = (Categories = "Reaction"))
	FGameplayTagContainer IgnoredReactions;

	/**
	 * The sides a blow can come in from, by the way each faces from the avatar (X forward, Y right, Z up). The closest to where the blow comes from goes
	 * in the animation's context. Without one facing up or down, only where it comes from along the ground counts.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Direction", meta = (Categories = "Direction", ForceInlineRow))
	TMap<FGameplayTag, FVector> Directions;

	/** How far the avatar turns as it starts reacting, for the blow to come in squarely from its side. */
	UPROPERTY(EditDefaultsOnly, Category = "Direction", meta = (ClampMin = "0", ClampMax = "180", Units = "Degrees"))
	float MaxTurn = 45.0f;

	/**
	 * Reactions, and their children, that turn the avatar all the way round to face whoever caused them, such as Reaction.Block, whatever Max Turn
	 * says. The side ahead goes in the animation's context.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Direction", meta = (Categories = "Reaction"))
	FGameplayTagContainer FaceInstigator;

	/** How long that turn takes; zero turns at once. */
	UPROPERTY(EditDefaultsOnly, Category = "Direction", meta = (ClampMin = "0", Units = "Seconds"))
	float TurnTime = 0.1f;

	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** Its Source Object, when that is a Reaction Directions asset. */
	const UKzReactionDirections* GetOverrides() const;
	float GetTurnTime() const;

	/** The side the blow comes in from, and turns the avatar toward it; or with bFaceInstigator, the side ahead, turning to face whoever caused it. */
	FGameplayTag FaceBlow(AActor& Avatar, const FVector& Blow, const FVector& FromInstigator, bool bFaceInstigator);

	void TickTurn();
	void OnAnimationEnded(bool bInterrupted);

	TSharedPtr<FKzAnimationPlay> Play;

	/** Along the ground, normalized. */
	FVector KnockbackDirection = FVector::ZeroVector;
	float Knockback = 1.0f;

	float TurnFrom = 0.0f;
	float TurnBy = 0.0f;
	float TurnElapsed = 0.0f;
	FTimerHandle TurnTimer;
};