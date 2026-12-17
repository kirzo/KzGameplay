// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Items/KzItemFragment.h"
#include "AttributeSet.h"
#include "GameplayTagContainer.h"
#include "Abilities/KzEffectApplication.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzItemFragment_Equippable.generated.h"

class AActor;
class UStreamableRenderAsset;
class UKzEquipmentComponent;
class UAbilitySystemComponent;
class UKzItemComponent;
struct FKzEquipEvent;

/** Defines how the item is represented visually when equipped. */
UENUM(BlueprintType)
enum class EKzEquipmentSpawnMode : uint8
{
	SpawnActor,
	SpawnMesh
};

/** A scalar parameter of the item's materials that shows an attribute of its holder, such as a blade that glows as its guard wears. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzAttributeParameter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parameter")
	FName Parameter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parameter")
	FGameplayAttribute Attribute;

	/** If set, the parameter gets Attribute divided by it, 0 to 1, such as Guard over MaxGuard. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parameter")
	FGameplayAttribute MaxAttribute;

	/** The parameter gets 1 minus the value, such as how worn the guard is instead of how much is left. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parameter")
	bool bInvert = false;

	/** The value for an ability system, or none without its attributes. */
	TOptional<float> GetValue(const UAbilitySystemComponent& ASC) const;
};

/** Defines the rules and visuals for equipping this item in the character's hands/slots. */
UCLASS(ClassGroup = "Equipment", DisplayName = "Equippable")
class KZGAMEPLAY_API UKzItemFragment_Equippable : public UKzItemFragment
{
	GENERATED_BODY()

public:
	UKzItemFragment_Equippable();

	/** If true, the system will attempt to equip this item immediately upon picking it up, bypassing the backpack if possible. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	bool bAutoEquip = false;

	/** The specific equipment slot this item goes into (e.g., Equipment.Slot.Hand.Right). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (Categories = "Equipment.Slot"))
	FGameplayTag TargetSlot;

	/**
	 * How many slots can hold the item at once, of one equipment or of several: two for a rope, one at each end. Above one, the item needs
	 * custom attachment and its own World Actor, and cannot be Storable: every slot holds the same actor.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (ClampMin = 1))
	int32 MaxHolders = 1;

	/**
	 * Slots tried in order when the Target Slot already holds this very item, such as the other end of a rope in the other hand. Whatever
	 * such a slot holds is unequipped first, as it would be from the Target Slot.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (Categories = "Equipment.Slot", EditCondition = "MaxHolders > 1"))
	TArray<FGameplayTag> ExtraSlots;

	/**
	 * If set, the item will visually attach to this socket instead of the Layout's default socket for the TargetSlot.
	 * Useful for items that occupy the hands logically but sit on the shoulder or use a special IK socket. Extra Slots keep their own.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FName SocketOverride = NAME_None;

	/**
	 * If true, the equipment does not attach the item's actor: the actor hangs itself where each slot holds it, as its ItemComponent's
	 * On Held and On Released tell it on every machine.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	bool bUseCustomAttachment = false;

	/** How this item should be instantiated when equipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	EKzEquipmentSpawnMode EquipmentSpawnMode = EKzEquipmentSpawnMode::SpawnActor;

	/** If true, uses a different Actor class when equipped instead of the default WorldActorClass. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (EditCondition = "EquipmentSpawnMode == EKzEquipmentSpawnMode::SpawnActor", EditConditionHides))
	bool bOverrideEquipmentActor = false;

	/** The specialized actor class to spawn when equipped (e.g., a weapon with shooting logic). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (EditCondition = "EquipmentSpawnMode == EKzEquipmentSpawnMode::SpawnActor && bOverrideEquipmentActor", EditConditionHides))
	TSoftClassPtr<AActor> EquipmentActorClass;

	/** If true, completely disables physics collision on the spawned actor while equipped. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	bool bDisableCollisionOnEquip = true;

	/** The mesh to attach to the character. Can be a UStaticMesh or USkeletalMesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (EditCondition = "EquipmentSpawnMode == EKzEquipmentSpawnMode::SpawnMesh", EditConditionHides, AllowedClasses = "/Script/Engine.StaticMesh, /Script/Engine.SkeletalMesh"))
	TSoftObjectPtr<UStreamableRenderAsset> EquipmentMesh;

	/** Transform offset applied when the item is attached to an equipment socket. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	FTransform AttachmentOffset;

	/**
	 * Where the item goes when put away, still equipped, such as a sword to Equipment.Slot.Waist. That slot's socket holds it, and what its
	 * Target Slot grants goes away until it is drawn. None, it cannot be put away.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stow", meta = (Categories = "Equipment.Slot"))
	FGameplayTag StowSlot;

	/** Shown in the stow slot instead of the item, such as the sword in its scabbard. None shows the item itself there. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stow", meta = (AllowedClasses = "/Script/Engine.StaticMesh, /Script/Engine.SkeletalMesh"))
	TSoftObjectPtr<UStreamableRenderAsset> StowedMesh;

	/** Transform offset at the stow slot's socket. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stow")
	FTransform StowedOffset;

	/**
	 * Capabilities the owner gains while this item is equipped: what this object lets you do that you
	 * could not do without it. The item names them and never learns what implements them.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (Categories = "Capability"))
	FGameplayTagContainer GrantedCapabilities;

	/** Tags automatically granted to the Owner's Ability System while this item is equipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	FGameplayTagContainer EquippedTags;

	/** Effects the owner has while this item is equipped, put away or not, such as the guard it gives with MaxGuard. Applied by the server. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	TArray<FKzEffectApplication> EquippedEffects;

	/** Material parameters of the item's meshes that show attributes of its holder while it is equipped, put away or not. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	TArray<FKzAttributeParameter> AttributeParameters;

	/** Action to execute when the item is equipped (e.g., granting an active ability). */
	UPROPERTY(EditAnywhere, Category = "Events")
	FScriptableAction OnEquippedAction;

	/** Tells the item's fragments that implement IKzEquipListener that it was equipped. The equipment component calls it on every machine but a dedicated server, as it shows the item. */
	void NotifyEquipped(const FKzEquipEvent& Event) const;

	/** Tells them it was put away, as the equipment component stops showing it. */
	void NotifyUnequipped(const FKzEquipEvent& Event) const;

	/** Helper to get the correct class to spawn when equipping as an actor. */
	TSoftClassPtr<AActor> GetEquippedActorClass(const TSoftClassPtr<AActor>& DefaultWorldClass) const
	{
		return bOverrideEquipmentActor ? EquipmentActorClass : DefaultWorldClass;
	}
};