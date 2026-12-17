// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "KzGraph.h"
#include "KzDefenseGraph.generated.h"

class AActor;
class UAbilitySystemComponent;
struct FKzHitDefense;

/** What a defense graph decides a hit by. */
struct FKzDefenseContext
{
	const AActor* Attacker = nullptr;
	const AActor* Defender = nullptr;
	const UAbilitySystemComponent* AttackerASC = nullptr;
	const UAbilitySystemComponent* DefenderASC = nullptr;

	/** The attack's and its Hit Window's. */
	FGameplayTagContainer AttackTags;

	/** How much the hit wears a guard down. */
	float GuardDamage = 0.0f;
};

/**
 * How hits are defended, from the Hit node: nodes lead by the defender, the attacker and the attack, and a Defend node stops the hit and says what
 * follows. An output left unlinked lets the hit in. The project's, in Kz Combat, takes every hit, and its Item Defense node asks the graphs of the
 * defender's equipped items, by their Defense fragment; without one, every hit goes to the items' graphs. Shared by every item that defends alike.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Defense Graph"))
class KZGAMEPLAY_API UKzDefenseGraph : public UKzGraph
{
	GENERATED_BODY()

public:
	static const FName EntryName;

	/** Given to the holder of an item that defends with this graph while it is equipped, such as Equipment.Defense.Block for the Block ability. */
	UPROPERTY(EditAnywhere, Category = "Defense")
	FGameplayTagContainer EquippedTags;

	/** Walks the project's graph for a hit, or the defender's items' graphs without one: true if a Defend node stops it, which OutDefense names. */
	static bool ResolveHit(const FKzDefenseContext& Context, FKzHitDefense& OutDefense);

	/** The graphs a hit on Defender may walk: the project's and its items'. */
	static void GetDefenderGraphs(const AActor& Defender, TArray<const UKzDefenseGraph*>& OutGraphs);

#if WITH_EDITOR
	virtual const UScriptStruct* GetNodeStruct() const override;
	virtual int32 GetMaxLinksPerOutput() const override { return 1; }
	virtual bool GetRequiredEntries(TArray<FName>& OutEntries) const override;
	virtual const UScriptStruct* GetRequiredEntryStruct() const override;
#endif

private:
	/** From the Hit node to a Defend node, if it reaches one. Item Defense asks the items' graphs only when bItems. */
	bool Walk(const FKzDefenseContext& Context, FKzHitDefense& OutDefense, bool bItems) const;

	static bool ResolveItems(const FKzDefenseContext& Context, FKzHitDefense& OutDefense);
};