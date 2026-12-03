// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Facts/KzFactTypes.h"
#include "ScriptableConditions/ScriptableCondition.h"
#include "ScriptableConditions/ScriptableCondition_Compare.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "KzFactScriptables.generated.h"

/** Compares a fact's count; 0 when it isn't there. For "not yet", Negate. */
UCLASS(DisplayName = "Fact", meta = (ConditionCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableCondition_Fact : public UScriptableCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	FGameplayTag Fact;

	UPROPERTY(EditAnywhere, Category = "Condition")
	EScriptableComparisonOp Operation = EScriptableComparisonOp::GreaterOrEqual;

	UPROPERTY(EditAnywhere, Category = "Condition")
	int32 Value = 1;

protected:
	virtual bool Evaluate_Implementation() const override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Whether the facts there match a query, with their parents: Quest.Bridge matches Quest.Bridge.Done. */
UCLASS(DisplayName = "Facts Match Query", meta = (ConditionCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableCondition_FactsMatchQuery : public UScriptableCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	FGameplayTagQuery Query;

protected:
	virtual bool Evaluate_Implementation() const override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** The facts tasks share: what they changed, to put it back on reset. */
UCLASS(Abstract)
class KZGAMEPLAY_API UScriptableTask_FactBase : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** If true, calling Reset() on this task puts back the counts the facts had before. */
	UPROPERTY(EditAnywhere, Category = "Facts")
	bool bRevertOnReset = false;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void ResetTask() override;

	/** Applies Facts, remembering the counts they had. */
	void Apply(const FKzFactSet& Facts);

private:
	TMap<FGameplayTag, int32> Previous;
};

/** Adds Count to a fact's count. */
UCLASS(DisplayName = "Add Fact", meta = (TaskCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableTask_AddFact : public UScriptableTask_FactBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Facts")
	FGameplayTag Fact;

	UPROPERTY(EditAnywhere, Category = "Facts")
	int32 Count = 1;

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Leaves a fact with Count; 0 removes it. */
UCLASS(DisplayName = "Set Fact", meta = (TaskCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableTask_SetFact : public UScriptableTask_FactBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Facts")
	FGameplayTag Fact;

	UPROPERTY(EditAnywhere, Category = "Facts", meta = (ClampMin = "0"))
	int32 Count = 1;

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

UCLASS(DisplayName = "Remove Fact", meta = (TaskCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableTask_RemoveFact : public UScriptableTask_FactBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Facts")
	FGameplayTag Fact;

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Applies several facts at once, written here or from a Fact Preset. */
UCLASS(DisplayName = "Apply Fact Set", meta = (TaskCategory = "Gameplay|Facts"))
class KZGAMEPLAY_API UScriptableTask_ApplyFactSet : public UScriptableTask_FactBase
{
	GENERATED_BODY()

public:
	/** Applied instead of Facts when set. */
	UPROPERTY(EditAnywhere, Category = "Facts")
	TObjectPtr<UKzFactPreset> Preset;

	UPROPERTY(EditAnywhere, Category = "Facts", meta = (EditCondition = "Preset == nullptr", EditConditionHides))
	FKzFactSet Facts;

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};