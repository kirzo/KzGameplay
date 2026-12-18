// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzFactWatcherComponent.generated.h"

/** A reaction to the facts: Met Action runs when Requirement becomes met, and is reset when it stops being met. */
USTRUCT()
struct KZGAMEPLAY_API FKzFactRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Facts")
	FScriptableRequirement Requirement;

	UPROPERTY(EditAnywhere, Category = "Facts", meta = (DisplayName = "Met Action"))
	FScriptableAction MetAction;

	bool bMet = false;
};

/**
 * How the world follows the facts without a Level Blueprint: a door open after something happened, an NPC there only in one
 * chapter, a reward given once. Each rule is checked apart: first right after the world's actors have begun play, then whenever a
 * fact changes or a game is loaded. A rule that becomes met runs its Met Action; one that stops being met resets it, so tasks with
 * Revert On Reset undo what they did.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzFactWatcherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKzFactWatcherComponent();

	UPROPERTY(EditAnywhere, Category = "Facts")
	TArray<FKzFactRule> Rules;

	/**
	 * When a save gives its owner back what it had (its Kz Save Component was restored), the first check only notes which rules are
	 * met and runs nothing: what they did was saved with it. For rewards, such as an item given once.
	 */
	UPROPERTY(EditAnywhere, Category = "Facts")
	bool bSkipWhenRestored = false;

	/** Checks the rules now, such as after something they read that isn't a fact changed. */
	UFUNCTION(BlueprintCallable, Category = "Facts")
	void Evaluate();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Whether the first check was made; until then, changes wait for it. */
	bool bChecked = false;

	void FirstEvaluate();
	void EvaluateRules(bool bRun);

	UFUNCTION()
	void HandleFactChanged(FGameplayTag Fact, int32 OldCount, int32 NewCount);
};