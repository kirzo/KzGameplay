// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "AttributeSet.h"
#include "GameplayTagAssetInterface.h"
#include "KzCinematicActor.h"
#include "Containers/KzPriorityStack.h"
#include "Pooling/KzActorPoolSubsystem.h"
#include "Curves/CurveFloat.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzCharacter.generated.h"

class AKzCharacter;
class FKzAnimationPlay;
class UKzAbilitySystemComponent;
class UKzAnimationSource;
class UKzCombatSet;
class UKzHealthSet;
class UKzCapabilityComponent;
class UKzInputHandlerComponent;
struct FInputActionValue;
struct FOnAttributeChangeData;
enum class ETriggerEvent : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzCharacterDiedSignature, AKzCharacter*, Character);

/** How a walk speed source sets the max walk speed. */
UENUM(BlueprintType)
enum class EKzWalkSpeedMode : uint8
{
	/** Speed, as it is. */
	Absolute,

	/** The base walk speed times Multiplier. */
	Multiplier
};

USTRUCT(BlueprintType)
struct FKzWalkSpeed
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	EKzWalkSpeedMode Mode = EKzWalkSpeedMode::Absolute;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (ClampMin = 0, EditCondition = "Mode == EKzWalkSpeedMode::Absolute", EditConditionHides))
	float Speed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (ClampMin = 0, EditCondition = "Mode == EKzWalkSpeedMode::Multiplier", EditConditionHides))
	float Multiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	int32 Priority = 0;

	/** The max walk speed it sets over a base walk speed. */
	float Resolve(float BaseSpeed) const { return Mode == EKzWalkSpeedMode::Multiplier ? BaseSpeed * Multiplier : Speed; }
};

/**
 * Base character with an ability system, capabilities, input and walk speed by source.
 *
 * Every character has an input handler so any of them can be possessed: without a player controller it binds
 * nothing, and the profiles its capabilities push are bound when a player takes it.
 *
 * It dies when its Death Attribute drops to 0, or when Die is called. A game without death leaves the attribute empty and never calls it.
 *
 * A sequence can take it, through a Kz Character binding: it cuts what it was doing, whoever controls it stops doing so, and it has State.Acting
 * until the sequence lets it go. Its abilities work meanwhile, so the sequence can press its inputs.
 *
 * Back in an actor pool it stops its abilities and montages, loses its active effects and comes back to life: a subclass applies the effects
 * of its BeginPlay again in On Released To Pool.
 */
UCLASS(Abstract)
class KZGAMEPLAY_API AKzCharacter : public ACharacter, public IAbilitySystemInterface, public IGameplayTagAssetInterface, public IKzPoolable, public IKzCinematicActor
{
	GENERATED_BODY()

public:
	AKzCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const override;

	/** Lets go of what the player holds, whose release would not arrive: a sprint held into a cinematic would go on after it. */
	virtual void DisableInput(APlayerController* PlayerController) override;

	/** Within the movement component's Coyote Time. */
	virtual bool CanJumpWhileFalling() const override;

	virtual void BeginActing(bool bTakesHits) override;
	virtual void SetPlacedBySequence(bool bPlaced) override;
	virtual void EndActing() override;

	/** Whether a sequence has it as one of its characters. */
	UFUNCTION(BlueprintPure, Category = "Cinematic")
	bool IsActing() const;

	/** The highest-priority source sets the max walk speed; on a tie, the last one pushed. Pushing a source again replaces it. */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	void PushMaxWalkSpeed(FName SourceID, const FKzWalkSpeed& WalkSpeed);

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void RemoveMaxWalkSpeed(FName SourceID);

	UFUNCTION(BlueprintPure, Category = "Death")
	bool IsDead() const;

	/** State.Dead, and it stops: abilities, input, and once on the ground, movement and collision, so the body takes no more hits. */
	UFUNCTION(BlueprintCallable, Category = "Death")
	void Die();

	/** Once it dies and the death animation starts. */
	UPROPERTY(BlueprintAssignable, Category = "Death")
	FKzCharacterDiedSignature OnDied;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities")
	TObjectPtr<UKzAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities")
	TObjectPtr<UKzCapabilityComponent> CapabilityComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UKzInputHandlerComponent> InputHandlerComponent;

	UPROPERTY()
	TObjectPtr<UKzHealthSet> HealthSet;

	UPROPERTY()
	TObjectPtr<UKzCombatSet> CombatSet;

	/** Walk speeds pushed while the character has the tag, with the tag's name as the source. */
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	TMap<FGameplayTag, FKzWalkSpeed> WalkSpeedByTag;

	/**
	 * Multiplies the max walk speed, whatever source sets it, by the slope of the ground along the movement, in degrees: positive uphill,
	 * negative downhill. Without keys, slopes change nothing.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	FRuntimeFloatCurve SlopeSpeedCurve;

	/** How fast the slope multiplier follows the ground, so a bump does not jolt the speed. 0 follows it at once. */
	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = 0))
	float SlopeInterpSpeed = 5.0f;

	/**
	 * Yaw rotation rate by ground speed, in degrees per second: fast from a standstill, so it does not slide sideways while it turns, and slower
	 * at a run, so it arcs. Without keys, the movement component's Rotation Rate stays. A Movement Profile with its own takes its place.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	FRuntimeFloatCurve RotationRateBySpeed;

	/** Caps the yaw rotation rate while the character has the tag, the slowest cap winning. 0 keeps its facing, so it strafes, as when blocking. */
	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = 0))
	TMap<FGameplayTag, float> RotationRateByTag;

	/**
	 * While the character has any of these tags it turns to its control rotation instead of its movement, so it strafes facing
	 * where its controller looks: the camera for a player, the focus for an AI, or the stick UKzGameplayAbility_Strafe follows.
	 * State.Strafing by default.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	FGameplayTagContainer FaceControlRotationTags;

	/**
	 * Runs whenever something possesses the character, a player or an AI, before the action for that kind: what both share. Undone when
	 * it is let go. Its context has the Character and its Controller.
	 */
	UPROPERTY(EditAnywhere, Category = "Possession", meta = (DisplayName = "On Possessed"))
	FScriptableAction OnPossessedAction;

	/** Runs when an AI possesses the character, such as Run StateTree with how it behaves. Undone when it is let go. */
	UPROPERTY(EditAnywhere, Category = "Possession", meta = (DisplayName = "On Possessed By AI"))
	FScriptableAction OnPossessedByAIAction;

	/** Runs when a player possesses the character. Undone when it is let go. */
	UPROPERTY(EditAnywhere, Category = "Possession", meta = (DisplayName = "On Possessed By Player"))
	FScriptableAction OnPossessedByPlayerAction;

	/** It dies when this attribute drops to 0, Health by default. Empty, it only dies when Die is called. */
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	FGameplayAttribute DeathAttribute;

	/**
	 * Plays on dying, with State.Dead in its context, and when the Death Attribute's drop came from an effect, that effect's dynamic tags, such as the
	 * killing combo hit's Attack Tags and Reaction. A montage left lying needs Enable Auto Blend Out off, or it stands back up.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Death")
	TObjectPtr<UKzAnimationSource> DeathAnimation;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnReleasedToPool_Implementation() override;

	/** Once it dies and the death animation starts, before On Died. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Death", meta = (DisplayName = "Died"))
	void ReceiveDied();

	/** Move goes to the movement component and Look turns the control rotation. Twin-stick facing is UKzGameplayAbility_Strafe's, on Input.Strafe. */
	UFUNCTION()
	virtual void HandleInputAxis(FGameplayTag InputTag, const FInputActionValue& Value, ETriggerEvent TriggerEvent);

private:
	/** Max walk speed with no source pushed: the movement component's at BeginPlay. */
	float BaseWalkSpeed = 0.0f;

	Kz::TPriorityStack<FKzWalkSpeed, false, FName, false> WalkSpeedStack;

	float SlopeMultiplier = 1.0f;

	/** Yaw rotation rate without curve or caps: the movement component's at BeginPlay. */
	float BaseRotationRate = 0.0f;

	/** The movement component's facing at BeginPlay, for when no Face Control Rotation Tag is left. */
	bool bBaseOrientRotationToMovement = false;
	bool bBaseUseControllerDesiredRotation = false;

	void UpdateMaxWalkSpeed();

	void UpdateSlopeMultiplier(float DeltaSeconds);

	void UpdateRotationRate();

	void HandleWalkSpeedTagChanged(const FGameplayTag Tag, int32 NewCount);

	void HandleFaceControlRotationTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** The kind-specific possession action running, so it is the one undone. Null while none runs. */
	FScriptableAction* RunningPossessionAction = nullptr;

	/** Runs the possession actions for the current controller, once: at BeginPlay, or on possession after it. */
	void RunPossessionActions();

	void ResetPossessionActions();

	/** The player it was taken from while it acts. */
	TWeakObjectPtr<APlayerController> ActingPlayer;

	bool bSparedByActing = false;

	/** State.Invulnerable while it acts, unless its binding takes hits. */
	void SetSparedByActing(bool bSpared);

	TSharedPtr<FKzAnimationPlay> DeathPlay;

	void HandleDeathAttributeChanged(const FOnAttributeChangeData& Data);

	/** Die, with what caused it in the death animation's context. */
	void DieFrom(const FGameplayTagContainer& CauseTags);

	/** Leaves the body where it lies: no more movement and nothing collides with it. */
	void SettleBody();
};