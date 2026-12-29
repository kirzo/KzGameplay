// Copyright 2026 kirzo

#include "Characters/KzCharacterTags.h"

namespace KzTags::Character
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player, "Character.Player", "Driven by a player. Which side it is on is its faction.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Capability_Jump, "Capability.Jump", "Can jump: grants UKzGameplayAbility_Jump.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Capability_Strafe, "Capability.Strafe", "Can strafe: grants UKzGameplayAbility_Strafe.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Strafing, "State.Strafing", "Faces its control rotation instead of its movement.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Pivoting, "State.Pivoting", "Turning back at a run: skidding to a stop before it leaves the other way.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Sliding, "State.Sliding", "Sliding, as the Slide ability starts it. The Movement Profile its database has for it says how.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Acting, "State.Acting", "A sequence has it as one of its characters, and neither its player nor its AI controls it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Footstep, "GameplayCue.Footstep", "A foot touching the ground, from the Footstep notify: sound, particles and footprint by surface.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Pivot, "GameplayCue.Pivot", "The foot planted in a pivot, from the Movement Profile: what it kicks up and its sound by surface.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Slide, "GameplayCue.Slide", "Sliding along the ground, on for as long as the Slide ability lasts.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Breath, "GameplayCue.Breath", "A breath going out, from the Breathing component: vapor at the mouth, with the effort as magnitude.");
}