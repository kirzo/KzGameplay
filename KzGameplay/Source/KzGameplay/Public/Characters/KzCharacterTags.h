// Copyright 2026 kirzo

#pragma once

#include "NativeGameplayTags.h"

namespace KzTags::Character
{
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player);

	/** The character can jump: grants UKzGameplayAbility_Jump. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Capability_Jump);

	/** The character can strafe: grants UKzGameplayAbility_Strafe. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Capability_Strafe);

	/** Faces its control rotation instead of its movement. On AKzCharacter's Face Control Rotation Tags by default. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Strafing);

	/** Turning back at a run: it skids to a stop and leaves the other way, as its Movement Profile says. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Pivoting);

	/** A sequence has it as one of its characters. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Acting);

	/** A foot touching the ground: the Footstep notify's cue by default. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Footstep);

	/** The foot planted in a pivot: a Movement Profile's Pivot Cue by default. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Pivot);

	/** A breath going out: the Breathing component's Exhale Cue by default. */
	KZGAMEPLAY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Breath);
}