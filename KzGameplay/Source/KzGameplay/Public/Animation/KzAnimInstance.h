// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "GameplayEffectTypes.h"
#include "KzAnimInstance.generated.h"

class UCharacterMovementComponent;

/** One value of the owner, or of one of its components, copied into an Anim Blueprint variable. */
USTRUCT()
struct KZGAMEPLAY_API FKzAnimPropertyMapping
{
	GENERATED_BODY()

	/** An actor class reads the owner itself; a component class reads the owner's first component of that class. */
	UPROPERTY(EditAnywhere, Category = "Mapping", meta = (AllowedClasses = "/Script/Engine.Actor,/Script/Engine.ActorComponent"))
	TSubclassOf<UObject> SourceClass;

	UPROPERTY(EditAnywhere, Category = "Mapping")
	FName SourceProperty;

	/** An Anim Blueprint variable of the same type. Float and double convert. */
	UPROPERTY(EditAnywhere, Category = "Mapping")
	FName TargetProperty;
};

/** Values of the owner and its components copied into Anim Blueprint variables on every update, such as a Breathing component's Phase. */
USTRUCT()
struct KZGAMEPLAY_API FKzAnimPropertyMap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Mapping")
	TArray<FKzAnimPropertyMapping> Mappings;

	/** Finds each mapping's source and properties. Sources the owner lacks are skipped. */
	void Initialize(UAnimInstance* AnimInstance);

	/** Game thread only: reads the sources. */
	void Update(UAnimInstance* AnimInstance) const;

	static bool CanCopy(const FProperty* Source, const FProperty* Target);

private:
	struct FBinding
	{
		TWeakObjectPtr<UObject> Source;
		const FProperty* SourceProperty = nullptr;
		const FProperty* TargetProperty = nullptr;
	};

	TArray<FBinding> Bindings;
};

/** Parent for Anim Blueprints: the owner's movement, and its tags and component values copied into variables. Which animations play is up to each Anim Blueprint. */
UCLASS()
class KZGAMEPLAY_API UKzAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	/** Owner gameplay tags mirrored into this Anim Blueprint's variables, such as State.Armed into bIsArmed. */
	UPROPERTY(EditDefaultsOnly, Category = "GameplayTags")
	FGameplayTagBlueprintPropertyMap GameplayTagPropertyMap;

	UPROPERTY(EditDefaultsOnly, Category = "Components")
	FKzAnimPropertyMap ComponentPropertyMap;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float GroundSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bHasAcceleration = false;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsFalling = false;

	virtual void NativeInitializeAnimation() override;
	virtual void NativeBeginPlay() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> MovementComponent;
};