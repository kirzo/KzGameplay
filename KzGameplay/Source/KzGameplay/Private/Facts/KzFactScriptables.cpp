// Copyright 2026 kirzo

#include "Facts/KzFactScriptables.h"
#include "Facts/KzFactSubsystem.h"

namespace
{
	bool Compare(int32 A, EScriptableComparisonOp Operation, int32 B)
	{
		switch (Operation)
		{
		case EScriptableComparisonOp::Equal:          return A == B;
		case EScriptableComparisonOp::NotEqual:       return A != B;
		case EScriptableComparisonOp::Less:           return A < B;
		case EScriptableComparisonOp::LessOrEqual:    return A <= B;
		case EScriptableComparisonOp::Greater:        return A > B;
		case EScriptableComparisonOp::GreaterOrEqual: return A >= B;
		}
		return false;
	}

	FText TagText(const FGameplayTag& Tag)
	{
		return Tag.IsValid() ? FText::FromName(Tag.GetTagName()) : INVTEXT("(no fact)");
	}
}

bool UScriptableCondition_Fact::Evaluate_Implementation() const
{
	const UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this);
	return Facts && Compare(Facts->GetFactCount(Fact), Operation, Value);
}

bool UScriptableCondition_FactsMatchQuery::Evaluate_Implementation() const
{
	const UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this);
	return Facts && Facts->MatchesQuery(Query);
}

void UScriptableTask_FactBase::Apply(const FKzFactSet& Facts)
{
	UKzFactSubsystem* Subsystem = UKzFactSubsystem::Get(this);
	if (!Subsystem)
	{
		return;
	}

	for (const TPair<FGameplayTag, int32>& Pair : Facts.Facts)
	{
		if (!Previous.Contains(Pair.Key))
		{
			Previous.Add(Pair.Key, Subsystem->GetFactCount(Pair.Key));
		}
	}
	Subsystem->ApplyFactSet(Facts, GetOwner());
}

void UScriptableTask_FactBase::ResetTask()
{
	if (bRevertOnReset)
	{
		if (UKzFactSubsystem* Subsystem = UKzFactSubsystem::Get(this))
		{
			for (const TPair<FGameplayTag, int32>& Pair : Previous)
			{
				Subsystem->SetFactCount(Pair.Key, Pair.Value, GetOwner());
			}
		}
	}
	Previous.Reset();
}

void UScriptableTask_AddFact::BeginTask()
{
	FKzFactSet Set;
	Set.Mode = EKzFactSetMode::Add;
	Set.Facts.Add(Fact, Count);
	Apply(Set);
	Finish();
}

void UScriptableTask_SetFact::BeginTask()
{
	FKzFactSet Set;
	Set.Facts.Add(Fact, Count);
	Apply(Set);
	Finish();
}

void UScriptableTask_RemoveFact::BeginTask()
{
	FKzFactSet Set;
	Set.Facts.Add(Fact, 0);
	Apply(Set);
	Finish();
}

void UScriptableTask_ApplyFactSet::BeginTask()
{
	Apply(Preset ? Preset->Facts : Facts);
	Finish();
}

#if WITH_EDITOR
FText UScriptableCondition_Fact::GetDisplayTitle() const
{
	const FText Op = StaticEnum<EScriptableComparisonOp>()->GetDisplayNameTextByValue(static_cast<int64>(Operation));
	return FText::Format(INVTEXT("{0} {1} {2}"), TagText(Fact), Op, Value);
}

FText UScriptableCondition_FactsMatchQuery::GetDisplayTitle() const
{
	return Query.IsEmpty() ? INVTEXT("Facts Match Query") : FText::Format(INVTEXT("Facts: {0}"), FText::FromString(Query.GetDescription()));
}

FText UScriptableTask_AddFact::GetDisplayTitle() const
{
	return FText::Format(INVTEXT("Add Fact {0} +{1}"), TagText(Fact), Count);
}

FText UScriptableTask_SetFact::GetDisplayTitle() const
{
	return FText::Format(INVTEXT("Set Fact {0} = {1}"), TagText(Fact), Count);
}

FText UScriptableTask_RemoveFact::GetDisplayTitle() const
{
	return FText::Format(INVTEXT("Remove Fact {0}"), TagText(Fact));
}

FText UScriptableTask_ApplyFactSet::GetDisplayTitle() const
{
	return Preset ? FText::Format(INVTEXT("Apply Fact Preset {0}"), FText::FromString(Preset->GetName())) : FText::Format(INVTEXT("Apply {0} Facts"), Facts.Facts.Num());
}
#endif