// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzEffectApplication.h"
#include "Animation/KzAnimationNotifyState.h"
#include "AttributeSet.h"
#include "Combat/KzComboNodes.h"
#include "Combat/KzTimeStop.h"
#include "GameplayTagContainer.h"
#include "KzGraphNode.h"
#include "ScriptableConditions/ScriptableCondition_Compare.h"
#include "KzDefenseNodes.generated.h"

struct FKzDefenseContext;

/** Whose tags a node leads by. */
UENUM()
enum class EKzDefenseTagSource : uint8
{
	Defender,
	Attacker,

	/** The attack's own and its Hit Window's, such as Attack.Unblockable. */
	Attack
};

/** Whom a node reads. */
UENUM()
enum class EKzDefenseSide : uint8
{
	Defender,
	Attacker
};

/** What an attribute is compared against. */
UENUM()
enum class EKzDefenseValue : uint8
{
	Constant,

	/** The hit's Guard Damage. */
	GuardDamage
};

/** Whom a Defend node's time stop stops. */
UENUM()
enum class EKzDefenseTimeStop : uint8
{
	/** The defender, the attacker being the Instigator, such as a hit stop on a block. */
	Defender,

	/** The attacker and those around that get its reaction, the defender being the Instigator, such as a slow motion on a parry. */
	Attackers
};

/** Base of defense nodes. */
USTRUCT()
struct KZGAMEPLAY_API FKzDefenseNode : public FKzGraphNode
{
	GENERATED_BODY()

	/** The output a hit takes, and the one to take instead when that leads nowhere, or none. */
	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const { OutFallback = NAME_None; return NAME_None; }
};

/** Where every hit starts. The graph keeps one. */
USTRUCT(meta = (DisplayName = "Hit", Hidden))
struct KZGAMEPLAY_API FKzDefenseNode_Entry : public FKzDefenseNode
{
	GENERATED_BODY()

	virtual FName GetEntryName() const override;
	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual void GetInputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override {}
	virtual FLinearColor GetColor() const override;
	virtual bool CanUserDelete() const override { return false; }
	virtual bool CanDuplicate() const override { return false; }
#endif
};

/** Leads by tags: the first case whose tags they have, and Default for the rest, or for a case left unlinked. */
USTRUCT(meta = (DisplayName = "Switch on Tags", Category = "Flow Control"))
struct KZGAMEPLAY_API FKzDefenseNode_SwitchOnTags : public FKzDefenseNode
{
	GENERATED_BODY()

	static const FName DefaultName;

	UPROPERTY(EditAnywhere, Category = "Switch")
	EKzDefenseTagSource Of = EKzDefenseTagSource::Defender;

	UPROPERTY(EditAnywhere, Category = "Switch", meta = (TitleProperty = "RequiredTags"))
	TArray<FKzComboTagCase> Cases;

	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override;
	virtual FSlateIcon GetIcon() const override;
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override;
	virtual void Validate(TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};

/** Leads In when the attacker stands within Angle in front of the defender, on the ground plane, and Out otherwise. */
USTRUCT(meta = (DisplayName = "In Front", Category = "Conditions"))
struct KZGAMEPLAY_API FKzDefenseNode_InFront : public FKzDefenseNode
{
	GENERATED_BODY()

	static const FName InName;
	static const FName OutName;

	UPROPERTY(EditAnywhere, Category = "In Front", meta = (ClampMin = "0", ClampMax = "360", Units = "Degrees"))
	float Angle = 120.0f;

	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override;
	virtual FSlateIcon GetIcon() const override;
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override;
#endif
};

/**
 * Leads Yes while they have had Tag for no longer than At Most, such as a parry in the first frames of a guard with State.Blocking, and No otherwise.
 * Reads the Kz Ability System Component, which keeps when each tag came.
 */
USTRUCT(meta = (DisplayName = "Tag Time", Category = "Conditions"))
struct KZGAMEPLAY_API FKzDefenseNode_TagTime : public FKzDefenseNode
{
	GENERATED_BODY()

	static const FName YesName;
	static const FName NoName;

	UPROPERTY(EditAnywhere, Category = "Tag Time")
	EKzDefenseSide Of = EKzDefenseSide::Defender;

	UPROPERTY(EditAnywhere, Category = "Tag Time")
	FGameplayTag Tag;

	UPROPERTY(EditAnywhere, Category = "Tag Time")
	FKzAnimTime AtMost = FKzAnimTime(6.0f, EKzAnimTimeUnit::Frames);

	/** How long whom it reads has had Tag; none while it does not. */
	TOptional<double> GetAge(const FKzDefenseContext& Context) const;

	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override;
	virtual FSlateIcon GetIcon() const override;
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override;
	virtual void Validate(TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};

/** Leads Yes when an attribute of theirs compares true against Value, such as Guard <= the hit's Guard Damage for a block that breaks, and No otherwise. */
USTRUCT(meta = (DisplayName = "Compare Attribute", Category = "Conditions"))
struct KZGAMEPLAY_API FKzDefenseNode_CompareAttribute : public FKzDefenseNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Compare")
	EKzDefenseSide Of = EKzDefenseSide::Defender;

	UPROPERTY(EditAnywhere, Category = "Compare")
	FGameplayAttribute Attribute;

	UPROPERTY(EditAnywhere, Category = "Compare")
	EScriptableComparisonOp Operator = EScriptableComparisonOp::LessOrEqual;

	UPROPERTY(EditAnywhere, Category = "Compare")
	EKzDefenseValue Value = EKzDefenseValue::GuardDamage;

	UPROPERTY(EditAnywhere, Category = "Compare", meta = (EditCondition = "Value == EKzDefenseValue::Constant", EditConditionHides))
	float Constant = 0.0f;

	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override;
	virtual FSlateIcon GetIcon() const override;
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override;
	virtual void Validate(TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};

/**
 * Asks the graphs of the defender's equipped items, not put away, in slot order, by their Defense fragment: the first that stops the hit does, and
 * Not Defended leads on when none does. Only in the project's graph.
 */
USTRUCT(meta = (DisplayName = "Item Defense", Category = "Defense"))
struct KZGAMEPLAY_API FKzDefenseNode_ItemDefense : public FKzDefenseNode
{
	GENERATED_BODY()

	static const FName NotDefendedName;

	virtual FName PickOutput(const FKzDefenseContext& Context, FName& OutFallback) const override;

#if WITH_EDITOR
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override;
#endif
};

/**
 * Stops the hit, by the name in Defense. The defender gets its effects, then the attacker and those around get theirs; then the reactions, the cue
 * and the time stop. Effects get the hit's damage as Data.Damage and its Guard Damage as Data.GuardDamage.
 */
USTRUCT(meta = (DisplayName = "Defend", Category = "Defense"))
struct KZGAMEPLAY_API FKzDefenseNode_Defend : public FKzDefenseNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Defend", meta = (Categories = "Defense"))
	FGameplayTag Defense;

	/** Off, the hit doesn't count, as if it had missed: no reactions, effects, cue nor time stop, such as against State.Invulnerable. */
	UPROPERTY(EditAnywhere, Category = "Defend")
	bool bCounts = true;

	/** The node's, and its hits' in the combat debug. */
	UPROPERTY(EditAnywhere, Category = "Defend", meta = (EditCondition = "bCounts", EditConditionHides))
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Defender", meta = (Categories = "Reaction", EditCondition = "bCounts", EditConditionHides))
	FGameplayTag DefenderReaction;

	/** Applied by the defender to itself, such as one that takes Data.GuardDamage off Guard. */
	UPROPERTY(EditAnywhere, Category = "Defender", meta = (EditCondition = "bCounts", EditConditionHides))
	TArray<FKzEffectApplication> DefenderEffects;

	/** Executed on the defender where the blow lands, attached to the item whose graph defends: sparks, a clang. */
	UPROPERTY(EditAnywhere, Category = "Defender", meta = (Categories = "GameplayCue", EditCondition = "bCounts", EditConditionHides))
	FGameplayTag Cue;

	/** Such as Reaction.Parried. A Hit Window's Attacker Reactions may name its own for this Defense. */
	UPROPERTY(EditAnywhere, Category = "Attacker", meta = (Categories = "Reaction", EditCondition = "bCounts", EditConditionHides))
	FGameplayTag AttackerReaction;

	/** Applied by the defender to the attacker, before its reaction, such as one that removes what would keep it from reacting. */
	UPROPERTY(EditAnywhere, Category = "Attacker", meta = (EditCondition = "bCounts", EditConditionHides))
	TArray<FKzEffectApplication> AttackerEffects;

	/** Whoever a hit could reach this far around the defender, in front or behind, gets the attacker's effects and reaction too, without its attack's tags. */
	UPROPERTY(EditAnywhere, Category = "Attacker", meta = (ClampMin = "0", Units = "Centimeters", EditCondition = "bCounts", EditConditionHides))
	float AroundRadius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Time Stop", meta = (EditCondition = "bCounts", EditConditionHides))
	FKzTimeStops TimeStop;

	UPROPERTY(EditAnywhere, Category = "Time Stop", meta = (EditCondition = "bCounts", EditConditionHides))
	EKzDefenseTimeStop Stops = EKzDefenseTimeStop::Defender;

#if WITH_EDITOR
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override { return Color; }
	virtual void GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const override {}
	virtual void Validate(TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};