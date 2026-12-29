// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTagContainer.h"
#include "KzCharacterMovementComponent.generated.h"

class UAbilitySystemComponent;
class UKzMovementProfile;

/**
 * Character movement with weight: on the ground it speeds up, stops and turns as a Movement Profile says. The owner's Database component
 * picks the profile by its tags, asked again whenever they change, so the same character can move one way armed and another wounded. Without a
 * profile it moves as the engine does.
 */
UCLASS()
class KZGAMEPLAY_API UKzCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	/** For when the owner's database has none for its tags. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Movement: Profile")
	TObjectPtr<UKzMovementProfile> DefaultProfile;

	/** The profile it moves with now, if any. */
	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	const UKzMovementProfile* GetProfile() const { return Profile; }

	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<const UKzMovementProfile> Profile;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle TagsChangedHandle;
	bool bProfileDirty = true;

	/** Asks the database again if the owner's tags changed. */
	void UpdateProfile();

	/** Whether the body turns to where it moves, and is free to. */
	bool TurnsToMovement() const;

	/** Where to head for a direction pressed, by how much it follows its facing, and the share of the acceleration it gets meanwhile. */
	FVector GetHeading(const FVector& Input, float& OutDrive) const;

	void CalcGroundVelocity(float DeltaTime, float BrakingDeceleration);
};