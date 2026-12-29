// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Core/KzDatabase.h"
#include "GameplayEffectTypes.h"
#include "KzAnimInstance.generated.h"

class UAbilitySystemComponent;
class UCharacterMovementComponent;
class UKzCharacterMovementComponent;
class UKzDatabaseComponent;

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

/** An asset the owner's database answers a query with, set into an Anim Blueprint variable. */
USTRUCT()
struct KZGAMEPLAY_API FKzAnimDatabaseMapping
{
	GENERATED_BODY()

	/** What to ask the owner's Database component. The owner's state is the context, so the row with the most of its tags wins. */
	UPROPERTY(EditAnywhere, Category = "Mapping")
	FKzDatabaseQuery Query;

	/** An object variable of the Anim Blueprint, such as a Blend Space. Tables of soft references to its type answer; with no answer it keeps its default. */
	UPROPERTY(EditAnywhere, Category = "Mapping")
	FName TargetProperty;
};

/** Assets of the owner's database set into Anim Blueprint variables, and asked for again whenever the owner's gameplay tags change, such as the locomotion Blend Space of an armed character. */
USTRUCT()
struct KZGAMEPLAY_API FKzAnimDatabaseMap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Mapping")
	TArray<FKzAnimDatabaseMapping> Mappings;

	/** Finds the owner's database and each mapping's variable, and listens to the owner's tags. */
	void Initialize(UAnimInstance* AnimInstance);

	/** Game thread only: asks again when the owner's tags changed. */
	void Update(UAnimInstance* AnimInstance);

private:
	struct FBinding
	{
		int32 Mapping = INDEX_NONE;
		const FObjectProperty* TargetProperty = nullptr;
	};

	TArray<FBinding> Bindings;
	TWeakObjectPtr<const UKzDatabaseComponent> Database;
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle TagsChangedHandle;
	bool bDirty = false;
};

/** Parent for Anim Blueprints: the owner's movement, and its tags, component values and database assets copied into variables. Which animations play is up to each Anim Blueprint. */
UCLASS()
class KZGAMEPLAY_API UKzAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	/** Owner gameplay tags mirrored into this Anim Blueprint's variables, such as State.Armed into bIsArmed. */
	UPROPERTY(EditDefaultsOnly, Category = "Property Maps")
	FGameplayTagBlueprintPropertyMap GameplayTagPropertyMap;

	UPROPERTY(EditDefaultsOnly, Category = "Property Maps")
	FKzAnimPropertyMap ComponentPropertyMap;

	UPROPERTY(EditDefaultsOnly, Category = "Property Maps")
	FKzAnimDatabaseMap DatabasePropertyMap;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float GroundSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bHasAcceleration = false;

	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsFalling = false;

	/** How fast it is turning, in degrees per second, positive to its right. Only with Kz movement, as those below. */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float TurnRate = 0.0f;

	/** How far the mesh already leans sideways, in degrees, positive to its right, for what hangs from it to follow. */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float Lean = 0.0f;

	/** Turning back at a run: skidding to a stop before it leaves the other way. */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsPivoting = false;

	virtual void NativeInitializeAnimation() override;
	virtual void NativeBeginPlay() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> MovementComponent;

	/** The same one, when it is a Kz one. */
	UPROPERTY(Transient)
	TObjectPtr<UKzCharacterMovementComponent> KzMovementComponent;
};