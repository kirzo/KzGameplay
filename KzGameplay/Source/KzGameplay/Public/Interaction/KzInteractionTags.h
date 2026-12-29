// Copyright 2026 kirzo

#pragma once

#include "NativeGameplayTags.h"

/**
 * Tags the interaction system speaks natively, so the pieces that ship together find each other without
 * being wired up by hand. The properties carrying them stay editable for anything that wants its own channel.
 */
namespace KzTags::Interaction
{
	/** An interaction began. Carries the interactable as OptionalObject. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Begun);

	/** An interaction ended, whatever ended it. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ended);

	/** The owner can interact. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Capability_Interact);

	/** Interacts with what the interactor focuses: the input of UKzGameplayAbility_Interact. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Interact);

	/** Lets go of or stops what the avatar does with an interactable: the input of UKzGameplayAbility_CancelInteraction. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Cancel);

	/** UKzGameplayAbility_Interact, which lives on only while it walks the avatar to an interaction spot. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Interact);

	/** Walking to an interaction spot, to interact on arrival. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Approaching);

	/** Holds a transportable (UKzTransportableComponent), with its hands on it. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Transporting);

	/** Asks a database for the step onto an interaction spot from close by; with Direction.Back, the one that steps back. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Animation_Step);
}
