// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/KzInteractableInterface.h"
#include "Levels/KzLevelGraph.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzLevelGate.generated.h"

class APawn;
class UArrowComponent;
class UBillboardComponent;
class UKzInteractableComponent;

/** What a player does to cross a gate. */
UENUM(BlueprintType)
enum class EKzLevelGateCrossing : uint8
{
	/** Being inside its shape. */
	Enter,

	/** Moving towards it, inside its shape. */
	WalkToward,

	/** Interacting with it, which lasts until it is crossed or they let go of it. */
	Interact,

	/** Nothing: only what calls Cross, such as a lever or a cinematic. */
	Script
};

/** Which players have to be at a gate to cross it. */
UENUM(BlueprintType)
enum class EKzLevelGateWho : uint8
{
	/** All of them: not the character of one who left. */
	Everyone,

	/** Any of them. The rest appear beside the first one through. */
	Anyone
};

/** Why a gate can't be crossed. */
UENUM(BlueprintType)
enum class EKzLevelGateLock : uint8
{
	None,

	/** No connection leaves by it: it is only a way in. */
	NoExit,

	/** A Required Fact of its connection is missing. */
	Facts,

	/** Its Requirement isn't met. */
	Requirement
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzLevelGateSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzLevelGateLockedSignature, EKzLevelGateLock, Lock);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzLevelGateReadySignature, int32, Ready, int32, Total);

/**
 * A gate of the game's Level Graph, placed in the map of its level: where the characters leave it and where they arrive. A door between
 * two levels is two of them, one in each map, at the same place of the world and each with its arrow pointing out of its level, on the
 * ground. What is attached to it is its door, which only one of the two shows at a time.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzLevelGate : public AActor, public IKzInteractableInterface
{
	GENERATED_BODY()

public:
	AKzLevelGate();

	/** Which gate of its level it is. One actor each. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate")
	FKzLevelGateRef Gate;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate")
	EKzLevelGateCrossing CrossBy = EKzLevelGateCrossing::Enter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate")
	EKzLevelGateWho Who = EKzLevelGateWho::Everyone;

	/** How long they have to keep at it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate", meta = (ClampMin = "0", Units = "Seconds", EditCondition = "CrossBy != EKzLevelGateCrossing::Script", EditConditionHides))
	float HoldTime = 0.0f;

	/** What it asks for besides the Required Facts of its connection, such as no encounter going on. */
	UPROPERTY(EditAnywhere, Category = "Gate")
	FScriptableRequirement Requirement;

	/** Runs when it opens, such as its door opening, and is reset when it closes, so tasks with Revert On Reset undo what they did. */
	UPROPERTY(EditAnywhere, Category = "Gate")
	FScriptableAction OpenAction;

	/** How long its door takes to close: once everyone is through, the level left stays that long. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate", meta = (ClampMin = "0", Units = "Seconds"))
	float CloseTime = 0.0f;

	/** Crosses it, whoever is at it, unless it is locked or something else is being crossed. */
	UFUNCTION(BlueprintCallable, Category = "Gate")
	bool Cross();

	/** Why it can't be crossed now, for the UI. */
	UFUNCTION(BlueprintPure, Category = "Gate")
	EKzLevelGateLock GetLock() const;

	/** How many players are ready to cross it, of how many there are, for the UI. */
	UFUNCTION(BlueprintPure, Category = "Gate")
	void GetReadyCount(int32& Ready, int32& Total) const { Ready = ReadyCount; Total = PlayerCount; }

	UFUNCTION(BlueprintPure, Category = "Gate")
	bool IsOpen() const { return bOpen; }

	/** The way is free: the next level is there. */
	UPROPERTY(BlueprintAssignable, Category = "Gate")
	FKzLevelGateSignature OnOpened;

	UPROPERTY(BlueprintAssignable, Category = "Gate")
	FKzLevelGateSignature OnClosed;

	/** They tried to cross it and it is locked. */
	UPROPERTY(BlueprintAssignable, Category = "Gate")
	FKzLevelGateLockedSignature OnLocked;

	UPROPERTY(BlueprintAssignable, Category = "Gate")
	FKzLevelGateReadySignature OnReadyChanged;

	FGuid GetGateID() const { return Gate.ID; }

	/** Level with the ground, into its level. */
	FVector GetWayIn() const;

	/** Called by the subsystem as it is crossed. */
	void SetOpen(bool bInOpen);

	/** Hides the gate and all that is attached to it, while the door of the other level's gate is the one seen. */
	void SetDoorHidden(bool bInHidden);

	/** Sets bAcross if going from one place to another goes through the gate, either way. */
	void UpdateAcross(const FVector& From, const FVector& To, bool& bAcross) const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

#if WITH_EDITOR
	/** Map Check: without a gate, with one that isn't of this map's level, or with the same one as another actor. */
	virtual void CheckForErrors() override;
#endif

protected:
	/** Where the players have to be to cross it, and what they interact with. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UKzInteractableComponent> InteractableComponent;

	virtual bool CanInteract_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable) override;
	virtual EKzInteractionResult GetInteractionResult_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable) override;
	virtual void OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, const FKzInteraction& Interaction) override;
	virtual bool GetInteractionAvailability_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, FGameplayTag& OutReason) override;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> ArrowComponent;

	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
#endif

private:
	int32 ReadyCount = 0;
	int32 PlayerCount = 0;
	float HeldTime = 0.0f;
	bool bOpen = false;

	/** Who has stopped being ready since they arrived or it was last tried, and so counts: arriving at a gate doesn't cross it back. */
	TArray<TWeakObjectPtr<const APawn>> Armed;

	/** Told already that it is locked, this time they are at it. */
	bool bToldLocked = false;

	/** What Set Door Hidden hid, to show just that again, and whether it had collision. */
	TMap<TWeakObjectPtr<AActor>, bool> HiddenDoor;

	bool IsReady(const APawn& Pawn) const;
	void SetReady(int32 Ready, int32 Total);
};