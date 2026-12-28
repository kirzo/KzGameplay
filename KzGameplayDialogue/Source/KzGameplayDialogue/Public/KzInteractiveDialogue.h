// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Graph/KzDialogueGraphInstance.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractableInterface.h"
#include "KzAsyncPlayDialogueContent.h"
#include "KzCinematicStage.h"
#include "KzDialogueContent.h"
#include "Math/Geometry/KzShapeInstance.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzInteractiveDialogue.generated.h"

class APlayerController;
class UArrowComponent;
class UBillboardComponent;
class UKzInteractorComponent;
class UKzSaveComponent;
class UKzSensorComponent;
class UScriptableActionRunner;
struct FKzOverlapResult;

/** What starts an interactive dialogue. */
UENUM(BlueprintType)
enum class EKzInteractiveDialogueStart : uint8
{
	/** The player interacts with it. */
	Interact,
	/** The player enters its shape. What keeps it from starting then is waited out while they stay inside. */
	Enter,
	/** Like Enter, and for as long as the player stays inside it starts again each time it ends, after its Cooldown. It never cuts others: it waits for its channel to be free. */
	Stay,
	/** Only something else, such as the Start Interactive Dialogue task. */
	Script
};

/** What a dialogue that was cut does the next time. */
UENUM(BlueprintType)
enum class EKzInteractiveDialogueCut : uint8
{
	/** It plays whole again. */
	StartOver,
	/** A graph goes on from where it was; anything else plays whole again. */
	Resume
};

/** How an interactive dialogue ended. */
UENUM(BlueprintType)
enum class EKzInteractiveDialogueEnd : uint8
{
	/** It played to its end; skipping it counts. */
	Completed,
	/** Something stopped it, such as another dialogue or a rule with End If Fails. */
	Cut,
	/** The player walked away, with Cut When Leaving. */
	Left,
	/** It never played: something more important holds its channel. */
	Rejected
};

/** Something an interactive dialogue can play, and when. */
USTRUCT(BlueprintType)
struct KZGAMEPLAYDIALOGUE_API FKzInteractiveDialogueEntry
{
	GENERATED_BODY()

	FKzInteractiveDialogueEntry();

	/** None plays no dialogue: it lasts as long as Start Action, as for inspecting something or praying. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (ShowOnlyInnerProperties))
	FKzDialogueContent Content;

	/** Puts the player in cinematic mode while it plays. The shot comes from the content, such as a graph with a Sequence node. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	bool bCinematic = false;

	/** For a sequence that brings its own copy of the player's character. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (EditCondition = "bCinematic", EditConditionHides))
	bool bHidePlayer = false;

	/** What must hold to play it. Empty always holds. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	FScriptableRequirement When;

	/** Times it plays before giving way to the next one, saved with the game. 0: always. One that is cut doesn't count. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (ClampMin = "0"))
	int32 Times = 0;
};

/**
 * Something in the world that says something: a comment on what the player looks at, a conversation, a shot with a camera, or an
 * action without words. It plays the first of its Contents that can play when the player interacts with it, enters its shape or
 * something starts it, and it isn't offered while it plays or with nothing left to play.
 *
 * Each placed copy shows only what is safe to change on it. The channel, the priority, the rules and the prompt are the class's: set
 * them in a Blueprint child. Its components show no details for the same reason.
 */
UCLASS(Blueprintable, HideCategories = (Input, Collision, Physics, LOD, Cooking, Replication, HLOD, Rendering), PrioritizeCategories = (Dialogue))
class KZGAMEPLAYDIALOGUE_API AKzInteractiveDialogue : public AActor, public IKzInteractableInterface, public IKzCinematicStage
{
	GENERATED_BODY()

public:
	AKzInteractiveDialogue();

	/** The first one whose When holds, with times left, plays. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	TArray<FKzInteractiveDialogueEntry> Contents;

	/** What must hold to use it at all. Empty always holds. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	FScriptableRequirement AvailableWhen;

	/** What it does while Available When doesn't hold: hide, or show and refuse with a reason. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides))
	EKzInteractionRuleFail WhenUnavailable = EKzInteractionRuleFail::Hide;

	/** Why it refuses, for the prompt. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact && WhenUnavailable == EKzInteractionRuleFail::Block", EditConditionHides))
	FGameplayTag UnavailableReason;

	UPROPERTY(EditAnywhere, Category = "Dialogue|Start")
	EKzInteractiveDialogueStart StartsOn = EKzInteractiveDialogueStart::Interact;

	/** Where the player can use it, or what they enter. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn != EKzInteractiveDialogueStart::Script", EditConditionHides))
	FKzShapeInstance Shape;

	/** How far beyond its shape the player notices it, without being able to use it yet. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides, ClampMin = "0", Units = "Centimeters"))
	float NearbyMargin = 500.0f;

	/** Where the prompt shows, relative to this. Its sprite in the editor shows there too. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (MakeEditWidget, EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides))
	FVector PromptOffset = FVector(0.0, 0.0, 100.0);

	/** Asks for its own Facing Angle instead of the player's. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides))
	bool bOverrideFacingAngle = false;

	/** How wide an arc in front of the player this must lie in to be used: 180 keeps them from using it with their back to it, 360 takes any. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact && bOverrideFacingAngle", EditConditionHides, ClampMin = "0", ClampMax = "360", Units = "Degrees"))
	float FacingAngle = 180.0f;

	/** Noticed and used only from in front of it, where its arrow points, as an inscription nobody reads from behind its wall. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides))
	bool bLimitFront = false;

	/** How wide an arc in front of this the player must stand in. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact && bLimitFront", EditConditionHides, ClampMin = "0", ClampMax = "360", Units = "Degrees"))
	float FrontAngle = 180.0f;

	/** The player walks to Approach Spot before it starts. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact", EditConditionHides))
	bool bApproach = false;

	/** Where the player stands and what they face, relative to this. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (MakeEditWidget, EditCondition = "StartsOn == EKzInteractiveDialogueStart::Interact && bApproach", EditConditionHides))
	FTransform ApproachSpot;

	/** Seconds after it ends before it can start again. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start", meta = (ClampMin = "0", Units = "Seconds"))
	float Cooldown = 0.0f;

	/** Runs as it starts, without holding the dialogue back, and is stopped and undone when it ends, however it ends. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|Start")
	FScriptableAction StartAction;

	/** Cuts it when the player gets further than Cut Distance or, with Stay, leaves its shape. Off, it goes on wherever they go. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|End")
	bool bCutWhenLeaving = false;

	/** Measured from this actor. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|End", meta = (EditCondition = "bCutWhenLeaving && StartsOn != EKzInteractiveDialogueStart::Stay", EditConditionHides, ClampMin = "0", Units = "Centimeters"))
	float CutDistance = 800.0f;

	/** What it does the next time after being cut. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|End")
	EKzInteractiveDialogueCut WhenCut = EKzInteractiveDialogueCut::StartOver;

	/** Runs every time it ends: with whether it played to its end as Completed, how it ended as Result, whether it had never been completed before as First Time, and the Exit a graph left through. What it does stays done. */
	UPROPERTY(EditAnywhere, Category = "Dialogue|End")
	FScriptableAction EndAction;

	/** The channel it plays on, whatever the content says. Empty takes the content's. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class", meta = (Categories = "Dialogue.Channel"))
	FGameplayTag Channel;

	/** Its priority there, whatever the content says. -1 takes the content's. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class", meta = (ClampMin = "-1"))
	int32 Priority = -1;

	/** What every one of them must meet, before its own Available When. One with End If Fails also cuts what plays when it stops holding. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class", meta = (TitleProperty = "{OnFail}: {Reason}"))
	TArray<FKzInteractionRule> Rules;

	/** What the prompt shows. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class")
	FText PromptText;

	/** What the prompt shows while the player is only nearby. Empty shows Prompt Text. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class")
	FText NearbyPromptText;

	/** Takes the player's gameplay input during a cinematic one. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class")
	bool bBlockPlayerInput = true;

	/** UI layers a cinematic one hides. */
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue Class", meta = (Categories = "UI.Layer"))
	FGameplayTagContainer HiddenUILayers;

	/**
	 * Starts it for a player, whatever Starts On says and wherever they stand. None takes the first player. Asked before it begins play, it starts as it does.
	 * @return False when its rules, its conditions or its cooldown refuse it, it already plays, or it has nothing left to play.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool Start(AActor* ForPlayer = nullptr);

	/** Cuts it. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void Stop();

	UFUNCTION(BlueprintPure, Category = "Dialogue")
	bool IsPlaying() const { return bPlaying; }

	/** Times one of its contents was completed. */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	int32 GetTimesPlayed(int32 Content) const { return TimesPlayed.IsValidIndex(Content) ? TimesPlayed[Content] : 0; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	/** Map Check: with nothing to play, or with a content not set. */
	virtual void CheckForErrors() override;

	/** Any sequence among its Contents, also inside a graph. */
	virtual bool CanPreview(const UMovieSceneSequence& InSequence) const override;

	/** Approach Spot or, without Approach, where it stands: in game the player starts from wherever they are. */
	virtual FTransform GetPreviewSpot() const override;
#endif

protected:
	virtual bool CanInteract_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable) override;
	virtual bool GetInteractionAvailability_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable, FGameplayTag& OutReason) override;
	virtual EKzInteractionResult GetInteractionResult_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable) override;
	virtual void OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable, const FKzInteraction& Interaction) override;

private:
	// Without edit specifiers: any would open the component's details on every placed copy.
	UPROPERTY()
	TObjectPtr<UKzInteractableComponent> Interactable;

	UPROPERTY()
	TObjectPtr<UKzSensorComponent> Sensor;

	UPROPERTY()
	TObjectPtr<UKzSaveComponent> SaveComponent;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;

	/** Its front, while Limit Front is on. */
	UPROPERTY()
	TObjectPtr<UArrowComponent> FrontArrow;
#endif

	/** By position in Contents. */
	UPROPERTY(SaveGame)
	TArray<int32> TimesPlayed;

	/** The content cut last, and where its graph was, for Resume. */
	UPROPERTY(SaveGame)
	int32 CutContent = INDEX_NONE;

	UPROPERTY(SaveGame)
	FKzDialogueGraphState CutState;

	UPROPERTY(Transient)
	TObjectPtr<UKzAsyncPlayDialogueContent> Playback;

	UPROPERTY(Transient)
	TObjectPtr<UScriptableActionRunner> StartRun;

	TWeakObjectPtr<UKzInteractorComponent> PlayingFor;
	TWeakObjectPtr<APlayerController> CinematicPlayer;
	int32 PlayingContent = INDEX_NONE;
	bool bPlaying = false;
	double CooldownEnd = 0.0;

	/** While something else starts it, when its front doesn't count. */
	bool bFromAnySide = false;

	FTimerHandle WatchTimer;

	/** Who entered while it couldn't start, waiting inside. With Stay, whoever is inside. */
	TWeakObjectPtr<AActor> WaitingInside;
	FTimerHandle EnterTimer;

	bool PlaysSomething(const FKzInteractiveDialogueEntry& Entry) const;

	/** The content that would play now, or INDEX_NONE. */
	int32 FindContent(UKzInteractorComponent* Interactor);

	/** Not playing nor cooling down, and with something to play. */
	bool CanOffer(UKzInteractorComponent* Interactor);
	bool IsAvailable(UKzInteractorComponent* Interactor);
	bool IsCoolingDown() const;

	/** Whether something plays on its channel. */
	bool IsChannelBusy() const;

	void Begin(UKzInteractorComponent* Interactor);

	/** While it plays: the player leaving, the rules with End If Fails, and the end of a content that lasts as long as Start Action. */
	void Watch();
	void End(EKzInteractiveDialogueEnd Result, FName Exit = NAME_None);

	/** Stops and undoes what it holds while it plays. */
	void Release();

	void TryEnter();
	void StopWaitingInside();

	UFUNCTION()
	void HandleContentEnded(EKzDialogueContentResult Result, FName Exit);

	UFUNCTION()
	void HandleEntered(const FKzOverlapResult& OverlapInfo);

	UFUNCTION()
	void HandleLeft(const FKzOverlapResult& OverlapInfo);
};