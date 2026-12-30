// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/KzComponentReference.h"
#include "GameplayTagContainer.h"
#include "KzSaveComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzOnSaveStateRestoredSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzOnSaveStateSavingSignature);

/** Which parts of the owner are saved. */
UENUM(BlueprintType)
enum class EKzSaveTarget : uint8
{
	ActorOnly             UMETA(DisplayName = "Actor Only"),
	ActorAndComponents    UMETA(DisplayName = "Actor and All Components"),
	SpecificComponents    UMETA(DisplayName = "Specific Components Only")
};

/** How the save knows the actor again. */
UENUM(BlueprintType)
enum class EKzSaveIdentity : uint8
{
	/** Placed in a level: an id made in the editor. */
	Placed,

	/** A fixed name, for one-of-a-kind actors made while playing, such as the player: as they appear they take what was saved under it. */
	Named,

	/** Made while playing and kept, such as a dropped item: its class, map and transform are saved, and the map spawns it again with its state. One placed in a level is known by its place, as Placed, until it is taken to another. */
	Spawned
};

/**
 * Saves its owner with the game: the SaveGame properties of the actor, of its components or of some of them. It is captured on
 * every save, as its level streams out and as the map changes, and its state comes back before BeginPlay. Destroyed while
 * playing, it is remembered and doesn't come back. An item someone holds isn't saved as loose: whoever holds it has it in their equipment.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzSaveComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKzSaveComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save")
	EKzSaveIdentity Identity = EKzSaveIdentity::Placed;

	/** Made in the editor for each actor placed in a level. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Save", meta = (EditCondition = "Identity == EKzSaveIdentity::Placed", EditConditionHides, SkipUCSModifiedProperties))
	FGuid UniqueSaveID;

	/** One actor at a time uses it. Players of the same class at once each have their own under it, in the order they come in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (EditCondition = "Identity == EKzSaveIdentity::Named", EditConditionHides))
	FName SaveName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save")
	EKzSaveTarget SaveTarget = EKzSaveTarget::ActorOnly;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (EditCondition = "SaveTarget == EKzSaveTarget::SpecificComponents", EditConditionHides))
	TSet<FKzComponentReference> ComponentsToSave;

	/** Where it is. Spawned actors always keep theirs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (EditCondition = "Identity != EKzSaveIdentity::Spawned", EditConditionHides))
	bool bSaveTransform = false;

	/** Destroyed while playing, it doesn't come back. Spawned actors destroyed are forgotten either way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (EditCondition = "Identity != EKzSaveIdentity::Spawned", EditConditionHides))
	bool bRememberDestroyed = true;

	/** Forget Save Group forgets those of this group at once, such as enemies that come back when the player rests. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save")
	FGameplayTag ResetGroup;

	/** Right before it is saved, so it can copy live state, such as its velocity, into its SaveGame variables. */
	UPROPERTY(BlueprintAssignable, Category = "Save")
	FKzOnSaveStateSavingSignature OnStateSaving;

	/** Its saved state came back, before BeginPlay; this fires as it begins play. */
	UPROPERTY(BlueprintAssignable, Category = "Save")
	FKzOnSaveStateRestoredSignature OnStateRestored;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	bool bHasBeenRestored = false;

	/** Writes its state into the game being played, to be on disk with the next save. Every save does it anyway. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void CaptureState();

	/** The id it is saved under; invalid when it has none, such as a Placed one spawned while playing. */
	UFUNCTION(BlueprintPure, Category = "Save")
	FGuid GetSaveID() const { return SaveID; }

	/** Whether it was placed in a level: spawned while playing, it has its class's id, which is no place's. */
	bool IsPlaced() const;

	/** The game it registered in; a load, revert or new game makes it stale. */
	int32 GetGeneration() const { return Generation; }

	/** Forget Save Group forgot it, or it went with whoever held it: it isn't saved again until the map reloads it. */
	bool bForgotten = false;

protected:
	virtual void InitializeComponent() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	virtual void OnComponentCreated() override;
	virtual void PostDuplicate(bool bDuplicateForPIE) override;
	virtual void PostEditImport() override;
	virtual void PostLoad() override;
#endif

private:
	FGuid SaveID;
	int32 Generation = INDEX_NONE;

	friend class UKzSaveSubsystem;
};