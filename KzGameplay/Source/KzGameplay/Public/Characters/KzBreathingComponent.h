// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "KzBreathingComponent.generated.h"

class AController;
class APawn;
class UAudioComponent;
class USceneComponent;
class USoundBase;

/** How a tag tires its owner. */
USTRUCT()
struct FKzEffortSource
{
	GENERATED_BODY()

	/** Effort added each second while the owner has the tag. Meanwhile, it doesn't recover. */
	UPROPERTY(EditAnywhere, Category = "Effort", meta = (ClampMin = 0))
	float PerSecond = 0.0f;

	/** Effort added once, as the owner gets the tag. */
	UPROPERTY(EditAnywhere, Category = "Effort", meta = (ClampMin = 0))
	float OnAdded = 0.0f;
};

/** How it breathes from an effort up. */
USTRUCT()
struct FKzBreathLevel
{
	GENERATED_BODY()

	/** Each breath takes the last level whose Min Effort the effort reaches. */
	UPROPERTY(EditAnywhere, Category = "Breathing", meta = (ClampMin = 0, ClampMax = 1))
	float MinEffort = 0.0f;

	/** Seconds per breath, picked between Min and Max for each one. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	FFloatInterval Period = FFloatInterval(3.5f, 4.5f);

	/** Plays as the breath starts. A whole breath in one sound goes here. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	TObjectPtr<USoundBase> InhaleSound;

	/** Plays as the air starts going out, at Inhale Fraction of the breath. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	TObjectPtr<USoundBase> ExhaleSound;

	/** How deep the breath is: the alpha of an additive chest animation, whose pose is the deepest breath. */
	UPROPERTY(EditAnywhere, Category = "Breathing", meta = (ClampMin = 0, ClampMax = 1))
	float Depth = 1.0f;
};

/** Breathing while the owner has a tag, such as afraid or hurt. */
USTRUCT()
struct FKzBreathingState
{
	GENERATED_BODY()

	/** With several states at once, the highest priority breathes. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	int32 Priority = 0;

	/** In place of the component's levels. Empty keeps them. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	TArray<FKzBreathLevel> Levels;

	/** Float parameters for its breath sounds, so one Sound Cue or MetaSound can sound different in this state. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	TMap<FName, float> SoundParameters;
};

/**
 * Breathes on its own clock, apart from the animations: a breath every Period of the level its effort reaches, with its sounds at the
 * mouth, an exhale cue such as vapor, and Phase and Depth for an additive chest animation. Effort rises with the owner's tags and
 * Add Effort, falls back at Recovery, and reaches every breath sound as the float parameter Effort.
 *
 * Cosmetic: each machine runs it from the owner's tags, its own and those of its components, such as a dialogue speaker's.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent, DisplayName = "Breathing"))
class KZGAMEPLAY_API UKzBreathingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKzBreathingComponent();

	/** Breathes only while a local player controls the owning pawn. Off, its tick stops, effort included. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	bool bOnlyPlayerControlled = true;

	/** What tires the owner. */
	UPROPERTY(EditAnywhere, Category = "Breathing|Effort")
	TMap<FGameplayTag, FKzEffortSource> EffortByTag;

	/** Effort lost each second while no tag tires the owner. */
	UPROPERTY(EditAnywhere, Category = "Breathing|Effort", meta = (ClampMin = 0))
	float Recovery = 0.1f;

	/** From the lowest Min Effort up. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	TArray<FKzBreathLevel> Levels;

	UPROPERTY(EditAnywhere, Category = "Breathing")
	TMap<FGameplayTag, FKzBreathingState> StatesByTag;

	/** Where in each breath the air starts going out, from 0 to 1. */
	UPROPERTY(EditAnywhere, Category = "Breathing", meta = (ClampMin = 0, ClampMax = 1))
	float InhaleFraction = 0.4f;

	/** While the owner has any, no breath is heard and the one sounding fades out. The clock keeps going. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	FGameplayTagContainer MuteTags;

	/** Socket or bone of the mouth on the owner's mesh, where the sounds and the exhale cue start. */
	UPROPERTY(EditAnywhere, Category = "Breathing")
	FName MouthSocket = TEXT("head");

	/** Executed locally on the owner at each exhale, at the mouth and facing where the owner faces, with the effort as magnitude. */
	UPROPERTY(EditAnywhere, Category = "Breathing|Exhale", meta = (Categories = "GameplayCue"))
	FGameplayTag ExhaleCue;

	/** The owner's tags the exhale cue needs, such as none of being indoors. */
	UPROPERTY(EditAnywhere, Category = "Breathing|Exhale")
	FGameplayTagRequirements ExhaleCueTags;

	/** From 0, at rest, to 1. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Breathing")
	float Effort = 0.0f;

	/** Where the current breath is, from 0 to 1: air in until Inhale Fraction, out from there. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Breathing")
	float Phase = 0.0f;

	/** The current breath's Depth. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Breathing")
	float Depth = 0.0f;

	/** Tires the owner at once, such as the Effort notify on an attack. */
	UFUNCTION(BlueprintCallable, Category = "Breathing")
	void AddEffort(float Amount);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	/** The owner's components with gameplay tags, found as it begins play. */
	TArray<TWeakObjectPtr<UActorComponent>> TagComponents;

	/** The effort tags the owner had last tick, to tell when one is added. */
	FGameplayTagContainer HeldEffortTags;

	/** Breath sounds that may still be playing, to fade out when muted. */
	TArray<TWeakObjectPtr<UAudioComponent>> Sounds;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> ExhaleSound;

	/** The state of the current breath, none for the component's levels. */
	FGameplayTag StateTag;

	float BreathTime = 0.0f;
	float BreathPeriod = 1.0f;
	bool bExhaled = true;
	bool bMuted = false;

	UFUNCTION()
	void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	void UpdatePlayerControl();
	void FadeOutSounds();
	void GatherTags(FGameplayTagContainer& OutTags) const;
	void UpdateEffort(const FGameplayTagContainer& Tags, float DeltaTime);
	void StartBreath(const FGameplayTagContainer& Tags);
	void Exhale(const FGameplayTagContainer& Tags);
	void PlaySound(USoundBase* Sound);
	USceneComponent* GetMouthComponent() const;
};