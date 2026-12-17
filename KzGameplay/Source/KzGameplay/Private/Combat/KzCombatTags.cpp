// Copyright 2026 kirzo

#include "Combat/KzCombatTags.h"

namespace KzTags::Combat
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invulnerable, "State.Invulnerable", "Combo hits go through, unless they are Attack.Undodgeable.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Parrying, "State.Parrying", "Combo hits within an equipped Defense item's parry angle are parried: the attacker reacts with Reaction.Parried.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Blocking, "State.Blocking", "Combo hits within an equipped Defense item's block angle are blocked, unless they are Attack.Unblockable.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_GuardBroken, "State.GuardBroken", "The guard broke and can't be raised again yet, for the Defense item's Broken Time.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_SuperArmor, "State.SuperArmor", "Takes combo hits without reacting, so its action goes on: the damage and the hit stop land, but the mesh does not shake. Given by an effect that also raises MaxPoise, it breaks once hits empty Poise.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "Dead, until whoever handles death says otherwise.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attacking, "State.Attacking", "Playing a combo, from its first attack until it ends.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_ComboWindow, "State.ComboWindow", "A Combo Window of the attack playing is open: a press of the combo's inputs chains now.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Reacting, "State.Reacting", "Playing a hit reaction, from the hit until it ends.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combo_Window, "Combo.Window", "Root of the names of Combo Windows, which Switch on Window leads by. The attacker has the name while its window is open.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Kind, "Ability.Kind", "Root of the kinds of action an ability can be, in its Asset Tags, for Cancelable By lists to name them rather than single abilities.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Kind_Attack, "Ability.Kind.Attack", "An ability that attacks, such as a combo.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Kind_Defense, "Ability.Kind.Defense", "An ability that defends, such as a dodge, a block or a parry.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_HitReaction, "Ability.HitReaction", "The hit reaction ability, for others to cancel it, such as a dodge out of a stagger.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Attack_Unblockable, "Attack.Unblockable", "Neither blocked nor parried.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Attack_Undodgeable, "Attack.Undodgeable", "Hits through State.Invulnerable.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Attack_GuardBreak, "Attack.GuardBreak", "Breaks a block: Reaction.GuardBreak instead of Reaction.Block.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_Targeted, "Combat.Targeted", "Gameplay event to whom an attack picks as its target, as the attack starts, before any hit. Instigator: the attacker.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction, "Reaction", "Events of how someone takes a combo hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Hit, "Reaction.Hit", "A hit whose Hit Window asks for no reaction of its own.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Block, "Reaction.Block", "The defender blocked a hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_GuardBreak, "Reaction.GuardBreak", "The defender's block broke: a Guard Break attack, or a hit that wore its guard through.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Parry, "Reaction.Parry", "The defender parried a hit, which the Block ability plays.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Parried, "Reaction.Parried", "The attacker's hit was parried.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Blocked, "Reaction.Blocked", "The attacker's hit was blocked: it bounces off.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Equipment_Defense_Block, "Equipment.Defense.Block", "An equipped item can block.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Equipment_Defense_Parry, "Equipment.Defense.Parry", "An equipped item can parry.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Direction_Front, "Direction.Front", "The hit came from the front.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Direction_Back, "Direction.Back", "The hit came from behind.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Direction_Left, "Direction.Left", "The hit came from the left.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Direction_Right, "Direction.Right", "The hit came from the right.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitDirection_Thrust, "HitDirection.Thrust", "A Hit Direction preset: straight through the target, away from the attacker, such as a thrust or a kick.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitDirection_RightToLeft, "HitDirection.RightToLeft", "A Hit Direction preset: a blow from the attacker's right to its left.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitDirection_LeftToRight, "HitDirection.LeftToRight", "A Hit Direction preset: a blow from the attacker's left to its right.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitDirection_Overhead, "HitDirection.Overhead", "A Hit Direction preset: downward, such as a blow from above.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitDirection_Uppercut, "HitDirection.Uppercut", "A Hit Direction preset: upward.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "Set By Caller magnitude of a combo hit's damage effect, which the Kz Damage execution reads.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Duration, "Data.Duration", "Set By Caller magnitude of how long an effect lasts, such as one that holds a reaction's Loop Window.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Poise, "Data.Poise", "Set By Caller magnitude of how much MaxPoise an effect gives, such as a super armor's.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_DamageReduction, "Data.DamageReduction", "Set By Caller magnitude of how much Damage Reduction an effect gives, such as 0.5 for half the damage.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Hit, "GameplayCue.Hit", "A hit landing, as an attack's Impact Cue on the target: particles and sound by surface, and the camera shake and rumble of taking it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Strike, "GameplayCue.Strike", "A hit landing, as an attack's Attacker Cue on the attacker: the camera shake and rumble of striking.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Block, "GameplayCue.Block", "A hit blocked, as a Defense item's Block Cue: sparks and a clang where the blow lands.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Time, "Time", "Root of what keeps its own time apart from its actor, for a Time Stop's Except to leave it running.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Time_MeshShake, "Time.MeshShake", "A mesh shaking, such as a body taking a hit.");
}