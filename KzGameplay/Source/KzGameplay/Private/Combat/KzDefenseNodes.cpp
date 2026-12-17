// Copyright 2026 kirzo

#include "Combat/KzDefenseNodes.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Combat/KzCombatDebug.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzDefenseGraph.h"
#include "GameFramework/Actor.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "KzDefenseNodes"

const FName FKzDefenseNode_SwitchOnTags::DefaultName(TEXT("Default"));
const FName FKzDefenseNode_InFront::InName(TEXT("In"));
const FName FKzDefenseNode_InFront::OutName(TEXT("Out"));
const FName FKzDefenseNode_TagTime::YesName(TEXT("Yes"));
const FName FKzDefenseNode_TagTime::NoName(TEXT("No"));
const FName FKzDefenseNode_ItemDefense::NotDefendedName(TEXT("NotDefended"));

namespace
{
	const UAbilitySystemComponent* GetASC(const FKzDefenseContext& Context, EKzDefenseSide Side)
	{
		return Side == EKzDefenseSide::Defender ? Context.DefenderASC : Context.AttackerASC;
	}

	bool Compare(float A, EScriptableComparisonOp Operator, float B)
	{
		switch (Operator)
		{
		case EScriptableComparisonOp::Equal:			return FMath::IsNearlyEqual(A, B);
		case EScriptableComparisonOp::NotEqual:			return !FMath::IsNearlyEqual(A, B);
		case EScriptableComparisonOp::Less:				return A < B;
		case EScriptableComparisonOp::LessOrEqual:		return A <= B;
		case EScriptableComparisonOp::Greater:			return A > B;
		case EScriptableComparisonOp::GreaterOrEqual:	return A >= B;
		default:										return false;
		}
	}
}

FName FKzDefenseNode_Entry::GetEntryName() const
{
	return UKzDefenseGraph::EntryName;
}

FName FKzDefenseNode_Entry::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = NAME_None;
	return TEXT("Out");
}

FName FKzDefenseNode_SwitchOnTags::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = DefaultName;
	const UAbilitySystemComponent* ASC = Of == EKzDefenseTagSource::Defender ? Context.DefenderASC : Of == EKzDefenseTagSource::Attacker ? Context.AttackerASC : nullptr;
	if (Of != EKzDefenseTagSource::Attack && !ASC)
	{
		return DefaultName;
	}

	const FKzComboTagCase* Case = Cases.FindByPredicate([&](const FKzComboTagCase& Each)
	{
		return !Each.RequiredTags.IsEmpty() && (ASC ? ASC->HasAllMatchingGameplayTags(Each.RequiredTags) : Context.AttackTags.HasAll(Each.RequiredTags));
	});
	return Case ? Case->GetOutputName() : DefaultName;
}

FName FKzDefenseNode_InFront::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = NAME_None;
	return Context.Attacker && Context.Defender && UKzCombatLibrary::IsInFront(*Context.Defender, Context.Attacker->GetActorLocation(), Angle) ? InName : OutName;
}

TOptional<double> FKzDefenseNode_TagTime::GetAge(const FKzDefenseContext& Context) const
{
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(GetASC(Context, Of));
	return ASC && Tag.IsValid() ? ASC->GetTagAge(Tag) : TOptional<double>();
}

FName FKzDefenseNode_TagTime::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = NAME_None;
	const TOptional<double> Age = GetAge(Context);
	const double Limit = AtMost.ToSeconds(nullptr);
#if WITH_GAMEPLAY_DEBUGGER
	if (Of == EKzDefenseSide::Defender && Context.Defender)
	{
		KzCombatDebug::TagTimeChecked(*Context.Defender, Tag, Age, Limit);
	}
#endif
	return Age.IsSet() && Age.GetValue() <= Limit ? YesName : NoName;
}

FName FKzDefenseNode_CompareAttribute::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = NAME_None;
	const UAbilitySystemComponent* ASC = GetASC(Context, Of);
	bool bFound = false;
	const float Current = ASC && Attribute.IsValid() ? ASC->GetGameplayAttributeValue(Attribute, bFound) : 0.0f;
	return bFound && Compare(Current, Operator, Value == EKzDefenseValue::GuardDamage ? Context.GuardDamage : Constant) ? FKzDefenseNode_TagTime::YesName : FKzDefenseNode_TagTime::NoName;
}

FName FKzDefenseNode_ItemDefense::PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const
{
	OutFallback = NAME_None;
	return NotDefendedName;
}

#if WITH_EDITOR
namespace
{
	const FLinearColor SwitchColor(0.08f, 0.26f, 0.08f);
	const FLinearColor ConditionColor(0.26f, 0.07f, 0.32f);

	FSlateIcon GetSwitchIcon()
	{
		return FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("GraphEditor.Switch_16x"));
	}

	FSlateIcon GetBranchIcon()
	{
		return FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("GraphEditor.Branch_16x"));
	}

	void AddYesNo(TArray<FKzGraphPinDesc>& OutPins, const FText& YesTooltip, const FText& NoTooltip)
	{
		OutPins.Add({ FKzDefenseNode_TagTime::YesName, LOCTEXT("Yes", "Yes"), NAME_None, YesTooltip });
		OutPins.Add({ FKzDefenseNode_TagTime::NoName, LOCTEXT("No", "No"), NAME_None, NoTooltip });
	}

	FText GetSideText(EKzDefenseSide Side)
	{
		return Side == EKzDefenseSide::Defender ? LOCTEXT("Defender", "Defender") : LOCTEXT("Attacker", "Attacker");
	}
}

FLinearColor FKzDefenseNode_Entry::GetColor() const
{
	return FLinearColor(0.4f, 0.06f, 0.06f);
}

FText FKzDefenseNode_SwitchOnTags::GetSubtitle() const
{
	return StaticEnum<EKzDefenseTagSource>()->GetDisplayNameTextByValue(static_cast<int64>(Of));
}

FLinearColor FKzDefenseNode_SwitchOnTags::GetColor() const
{
	return SwitchColor;
}

FSlateIcon FKzDefenseNode_SwitchOnTags::GetIcon() const
{
	return GetSwitchIcon();
}

void FKzDefenseNode_SwitchOnTags::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	for (const FKzComboTagCase& Case : Cases)
	{
		const FName Name = Case.GetOutputName();
		if (Case.RequiredTags.IsEmpty() || OutPins.ContainsByPredicate([Name](const FKzGraphPinDesc& Each) { return Each.Name == Name; }))
		{
			continue;
		}

		TArray<FString> Leaves;
		for (const FGameplayTag Tag : Case.RequiredTags)
		{
			Leaves.Add(Tag.GetTagLeafName().ToString());
		}
		OutPins.Add({ Name, FText::FromString(FString::Join(Leaves, TEXT(", "))), NAME_None, FText::Format(LOCTEXT("CaseTooltip", "Where it leads with {0}."), FText::FromString(Case.RequiredTags.ToStringSimple())) });
	}
	OutPins.Add({ DefaultName, LOCTEXT("Default", "Default"), NAME_None, LOCTEXT("DefaultTooltip", "Where it leads when no case above matches, or the one that does is left unlinked.") });
}

void FKzDefenseNode_SwitchOnTags::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	TSet<FName> Listed;
	for (const FKzComboTagCase& Case : Cases)
	{
		bool bListed = false;
		Listed.Add(Case.GetOutputName(), &bListed);
		if (Case.RequiredTags.IsEmpty())
		{
			OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("EmptyCase", "A case requires no tags; add them or remove it."), NAME_None));
		}
		else if (bListed)
		{
			OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("DuplicateCase", "Two cases require {0}."), FText::FromString(Case.RequiredTags.ToStringSimple())), NAME_None));
		}
	}
}

FText FKzDefenseNode_InFront::GetSubtitle() const
{
	return FText::Format(LOCTEXT("AngleSubtitle", "{0}\u00B0"), FText::AsNumber(Angle));
}

FLinearColor FKzDefenseNode_InFront::GetColor() const
{
	return ConditionColor;
}

FSlateIcon FKzDefenseNode_InFront::GetIcon() const
{
	return GetBranchIcon();
}

void FKzDefenseNode_InFront::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	OutPins.Add({ InName, LOCTEXT("In", "In"), NAME_None, LOCTEXT("InTooltip", "Where it leads when the attacker stands within Angle in front of the defender.") });
	OutPins.Add({ OutName, LOCTEXT("Out", "Out"), NAME_None, LOCTEXT("OutTooltip", "Where it leads when the attacker stands anywhere else.") });
}

FText FKzDefenseNode_TagTime::GetSubtitle() const
{
	const FText Unit = AtMost.Unit == EKzAnimTimeUnit::Frames ? LOCTEXT("FramesUnit", "f") : LOCTEXT("SecondsUnit", "s");
	return FText::Format(LOCTEXT("TagTimeSubtitle", "{0} {1} \u2264 {2} {3}"), GetSideText(Of), FText::FromName(Tag.GetTagLeafName()), FText::AsNumber(AtMost.Value), Unit);
}

FLinearColor FKzDefenseNode_TagTime::GetColor() const
{
	return ConditionColor;
}

FSlateIcon FKzDefenseNode_TagTime::GetIcon() const
{
	return GetBranchIcon();
}

void FKzDefenseNode_TagTime::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	AddYesNo(OutPins, LOCTEXT("TagTimeYesTooltip", "Where it leads while they have had Tag for no longer than At Most."), LOCTEXT("TagTimeNoTooltip", "Where it leads when they have had it longer, or don't have it."));
}

void FKzDefenseNode_TagTime::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Tag.IsValid())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoTag", "Pick the tag whose time it reads."), NAME_None));
	}
}

FText FKzDefenseNode_CompareAttribute::GetSubtitle() const
{
	const FText Against = Value == EKzDefenseValue::GuardDamage ? LOCTEXT("GuardDamage", "Guard Damage") : FText::AsNumber(Constant);
	const FText Operation = StaticEnum<EScriptableComparisonOp>()->GetDisplayNameTextByValue(static_cast<int64>(Operator));
	return FText::Format(LOCTEXT("CompareSubtitle", "{0} {1} {2} {3}"), GetSideText(Of), FText::FromString(Attribute.GetName()), Operation, Against);
}

FLinearColor FKzDefenseNode_CompareAttribute::GetColor() const
{
	return ConditionColor;
}

FSlateIcon FKzDefenseNode_CompareAttribute::GetIcon() const
{
	return GetBranchIcon();
}

void FKzDefenseNode_CompareAttribute::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	AddYesNo(OutPins, LOCTEXT("CompareYesTooltip", "Where it leads when the comparison is true."), LOCTEXT("CompareNoTooltip", "Where it leads when it is false, or they lack the attribute."));
}

void FKzDefenseNode_CompareAttribute::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Attribute.IsValid())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoAttribute", "Pick the attribute it compares."), NAME_None));
	}
}

void FKzDefenseNode_ItemDefense::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	OutPins.Add({ NotDefendedName, LOCTEXT("NotDefended", "Not Defended"), NAME_None, LOCTEXT("NotDefendedTooltip", "Where it leads when no item's graph stops the hit.") });
}

FText FKzDefenseNode_Defend::GetSubtitle() const
{
	return Defense.IsValid() ? FText::FromName(Defense.GetTagLeafName()) : FText::GetEmpty();
}

void FKzDefenseNode_Defend::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Defense.IsValid())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoDefense", "Name the defense, such as Defense.Block."), NAME_None));
	}
}
#endif

#undef LOCTEXT_NAMESPACE