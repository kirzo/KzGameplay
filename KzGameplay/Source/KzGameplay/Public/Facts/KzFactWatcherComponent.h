// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzFactWatcherComponent.generated.h"

/**
 * How the world follows the facts without a Level Blueprint: a door open after something happened, an NPC there only in one
 * chapter. Checks its Requirement as it begins play, after the saved game is restored, and whenever a fact changes: when it
 * becomes met, it runs Met Action; when it stops being met, it resets it, so tasks with Revert On Reset undo what they did.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzFactWatcherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKzFactWatcherComponent();

	UPROPERTY(EditAnywhere, Category = "Facts")
	FScriptableRequirement Requirement;

	UPROPERTY(EditAnywhere, Category = "Facts", meta = (DisplayName = "Met Action"))
	FScriptableAction MetAction;

	UFUNCTION(BlueprintPure, Category = "Facts")
	bool IsMet() const { return bMet; }

	/** Checks the Requirement now, such as after something it reads that isn't a fact changed. */
	UFUNCTION(BlueprintCallable, Category = "Facts")
	void Evaluate();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool bMet = false;

	UFUNCTION()
	void HandleFactChanged(FGameplayTag Fact, int32 OldCount, int32 NewCount);
};