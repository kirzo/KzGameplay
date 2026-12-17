// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Items/KzItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "KzItemFragment_Attack.generated.h"

class UKzComboGraph;

/** What an item attacks with: its combo. How hard it hits is its holder's Base Damage, which the item can raise with its Equipped Effects. */
UCLASS(ClassGroup = "Weapons", DisplayName = "Attack")
class KZGAMEPLAY_API UKzItemFragment_Attack : public UKzItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack")
	TSoftObjectPtr<UKzComboGraph> Combo;

	/** An item attacks from the hands, so it must be equippable. */
	virtual void GetRequiredFragments(TArray<TSubclassOf<UKzItemFragment>>& OutRequired) const override;
	virtual void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const override;
};