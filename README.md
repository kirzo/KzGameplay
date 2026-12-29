<p align="center">
  <img src="https://kirzo.dev/content/images/plugins/KzGameplay_banner.jpg" alt="KzGameplay Banner" width="512">
</p>

<h1 align="center">KzGameplay</h1>

<p align="center">
  <em>A modular, data-driven gameplay framework for Unreal Engine: tag-based input, capabilities and GAS, interaction, items and equipment, melee combat, AI, cameras, lighting, saves and checkpoints, and drop-in local co-op.</em>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine-5.9-blue?logo=unrealengine" alt="Unreal Engine 5.9" />
  <img src="https://img.shields.io/badge/language-C%2B%2B20-00599C?logo=c%2B%2B" alt="C++20" />
  <img src="https://img.shields.io/badge/Blueprint-ready-orange" alt="Blueprint ready" />
  <img src="https://img.shields.io/badge/license-MIT-green.svg" alt="MIT License" />
  <img src="https://img.shields.io/github/stars/kirzo/KzGameplay?style=social" alt="GitHub stars" />
</p>

---

## Table of Contents

- [Overview](#overview)
- [Plugins & Modules](#plugins--modules)
- [Feature Tour](#feature-tour)
  - [Characters](#characters)
  - [Input](#input)
  - [Capabilities & Abilities](#capabilities--abilities)
  - [Interaction](#interaction)
  - [Items, Inventory & Equipment](#items-inventory--equipment)
  - [Animation](#animation)
  - [Combos](#combos)
  - [Hits & Defense](#hits--defense)
  - [Time Stop](#time-stop)
  - [Sense & Targeting](#sense--targeting)
  - [Factions](#factions)
  - [AI](#ai)
  - [Encounters & Spawning](#encounters--spawning)
  - [Camera](#camera)
  - [Lighting](#lighting)
  - [Cinematic Mode](#cinematic-mode)
  - [Facts](#facts)
  - [Saves & Checkpoints](#saves--checkpoints)
  - [World Tools](#world-tools)
  - [Local Co-op](#local-co-op)
  - [Debugging](#debugging)
  - [Editor Tooling](#editor-tooling)
  - [Limbic Integration](#limbic-integration)
  - [KzUI Integration](#kzui-integration)
  - [KzDialogue Integration](#kzdialogue-integration)
- [Requirements](#requirements)
- [Installation](#installation)
- [Repository Layout](#repository-layout)
- [Related Projects](#related-projects)
- [Contributing](#contributing)
- [License](#license)
- [Author](#author)

---

## Overview

**KzGameplay** is an open-source gameplay framework for **Unreal Engine 5**, built on the **Gameplay Ability System**, **Enhanced Input**, **StateTree** and **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**. It covers the systems a character-driven game rebuilds every time: tag-based input with stackable modifiers, capabilities that grant an ability and its controls together, interaction, data-driven items, inventory and equipment, melee combat with graph-authored combos, blocks, parries, hit stops and slow motion, sensing and target scoring, factions, AI with attack tickets, engagement and encounters, a modular camera rig, a blending lighting rig, cinematic mode, facts, saves and checkpoints, and drop-in local co-op.

Two ideas run through all of it:

- **Everything talks through gameplay tags.** Input arrives as `Input.*` tags, what a character can do is a `Capability.*` tag, abilities and combat set and read `State.*` tags. An object asks for `Capability.Push`, never for the ability behind it.
- **Per-object behaviour is data.** Actions, conditions and requirements on components and assets (an interactable's *Interaction Action*, a checkpoint's *Respawn Action*, an encounter's *End When*) are ScriptableFramework blocks, so a door, a checkpoint or an arena is configured rather than scripted.

**Where to start:** derive your characters from `AKzCharacter`, give them a `UKzInputProfile` and a `UKzCapabilitySet`, then add the components of the systems you need (interactor, equipment, inventory, sensors...). Each section of the Feature Tour names the classes to begin with.

---

## Plugins & Modules

The repository holds **four plugins**. The integrations sit next to the core plugin, each in its own `.uplugin` and disabled by default, so KzGameplay never depends on them.

| Plugin | Modules | Enabled by default | Purpose |
| :--- | :--- | :---: | :--- |
| **`KzGameplay`** | `KzGameplay` (Runtime), `KzAI` (Runtime), `KzLighting` (Runtime), `KzGameplayUncooked` (UncookedOnly), `KzGameplayEditor` (Editor) | Yes | The framework. Needs KzLib and ScriptableFramework. |
| **`KzGameplayLimbic`** (*KzGameplay - Limbic Integration*) | `KzGameplayLimbic` (Runtime), `KzGameplayLimbicEditor` (Editor) | No | Limbic animation for items and attacks. Needs [Limbic](https://github.com/kirzo/Limbic). |
| **`KzGameplayUI`** (*KzGameplay - KzUI Integration*) | `KzGameplayUI` (Runtime) | No | Input prompts, interaction prompt, attribute bars and save indicator in KzUI. Needs [KzUI](https://github.com/kirzo/KzUI). |
| **`KzGameplayDialogue`** (*KzGameplay - KzDialogue Integration*) | `KzGameplayDialogue` (Runtime) | No | Interactive dialogues placed in the world. Needs [KzDialogue](https://github.com/kirzo/KzDialogue). |

Inside the core plugin:

- **`KzGameplay`** (Runtime): characters, input, capabilities and GAS, interaction, items, inventory and equipment, animation, combat, sense, factions, camera, cinematic mode, facts, saves and checkpoints, spawning, local co-op, and the Gameplay Debugger categories.
- **`KzAI`** (Runtime): the AI controller, StateTree schema, tasks and conditions, path following through input, steering, attack tickets, engagement and encounters. Builds on `KzGameplay`.
- **`KzLighting`** (Runtime): the lighting rig, lighting profiles and volumes, and the Sequencer lighting track. Depends on KzLib, ScriptableFramework and MovieScene, not on `KzGameplay`.
- **`KzGameplayUncooked`** (UncookedOnly): graph nodes, such as the *Kz Look At* anim node. Graph nodes can't live in an Editor module: the Blueprint compiler warns.
- **`KzGameplayEditor`** (Editor): asset factories and editors, the combo editor with its preview, validators, component visualizers, details customizations and the lighting track editor. Never enters cooked builds.

---

## Feature Tour

### Characters

- **`AKzCharacter`** (abstract): base character with a `UKzAbilitySystemComponent`, a `UKzCapabilityComponent`, a `UKzInputHandlerComponent` and the `UKzHealthSet` and `UKzCombatSet` attributes, so any character can be possessed by a player or an AI. It moves on `Input.Move` and turns its control rotation on `Input.Look`.
- **Movement by tag**: walk speeds pushed by source or by tag (`WalkSpeedByTag`), a slope speed curve, rotation rate by speed and by tag, and `FaceControlRotationTags` that make it face its control rotation instead of its movement (`State.Strafing` by default).
- **Movement Profile** (`UKzMovementProfile`): how a character speeds up, stops and turns by its speed, the pivot when it is pressed back at a run, shoving the pawns it runs into and the lean of its mesh. `UKzCharacterMovementComponent`, on every `AKzCharacter`, picks one from the owner's database by its tags, asked again whenever they change; without one it moves as the engine does. `MeshStepRate` turns the mesh in steps, to go with low frame rate animation. `CoyoteTime` lets a character still jump for a moment after walking off a ledge, and `JumpBufferTime` makes a jump pressed just before landing go off on landing; both are off at 0.
- **`UKzGameplayAbility_Slide`**: slides on the speed it came with, `State.Sliding` meanwhile, for a profile that coasts. Its cue carries the ground's physical material, so its effects can be picked by surface. Attacks, dodges and hits can carry part of the speed in and out of their movement windows (*Carry Speed*).
- **Possession actions**: *On Possessed*, *On Possessed By AI* and *On Possessed By Player* run Scriptable Actions and are undone when the character is let go, so how an AI drives a character travels with the character.
- **Death**: it dies when its `DeathAttribute` (Health by default) drops to 0, or on `Die`: `State.Dead`, the `DeathAnimation` and `OnDied`. It works with KzLib's actor pool: back in the pool, it stops its abilities, loses its active effects and comes back to life.
- **`AKzPlayerController`** tells its Blueprint when the pawn it controls dies (*Pawn Died*) and, like the AI controller, turns on the pawn's `Sensor.Perception` sensor while it drives it; **`AKzGameModeBase`** spawns the player at the current checkpoint.
- **`UKzBreathingComponent`** (*Breathing*): breathes on its own clock, with breath sounds at the mouth, an exhale gameplay cue, and `Phase` and `Depth` for an additive chest animation. Effort rises with the owner's tags and the *Effort* notify and recovers over time. Cosmetic, run on every machine.
- **`UKzLookAtComponent`** (*Look At*): where the head looks, from requests by source and priority (*Add Look At*, the *Look At* Scriptable and StateTree tasks) and, with *Look At Perceived*, the best of what the owner's `Sensor.Perception` sensor sees by attitude and a scoring profile. It clamps yaw and pitch and leaves `Location` and `Alpha` for the *Kz Look At* anim node. Weight by tag and the *Look At Weight* notify turn it down. Cosmetic, run on every machine.

### Input

- **`UKzInputProfile`** (data asset): a mapping context plus its input actions, each with an `Input.*` tag and a routing: `Ability` (digital, pressed into GAS as its Enhanced Input triggers fire, so *Hold* and *Tap* can share a key, and released as they end, with optional gameplay events) or `Analog` (the value runs through the modifier stack and is broadcast on `OnInputAxis`). Profiles are pushed and removed at runtime, so anything that brings new controls, such as a capability or an item, brings its keys with it.
- **`UKzInputHandlerComponent`**: turns Enhanced Input into gameplay tags and routes them into GAS. Inputs can be ignored by source and priority (`PushInputIgnore`), each tag has its own modifier stack (`PushInputModifier`), and `PressInput`, `ReleaseInput` and `SetInputAxis` let an AI press inputs exactly as a player would. `ReleaseHeldInputs` lets go of everything held; `AKzCharacter` calls it when its input is disabled, as in a cinematic.
- **Press Input task**: presses a pawn's inputs by tag, as its player would, in order and waiting for *Next When* between them, or holding the last one. Also a StateTree task in `KzAI`.
- **Input modifiers** (`UKzInputModifier`, stacked per input tag): *Camera Relative Movement*, *Camera Relative Direction* (twin-stick aiming), *Tether Constraint (Centripetal)*, *Primitive Sweep Constraint*, *Target Focus Constraint*, `UKzConeInputModifier`, *Block Movement Constraint* and *Input Capture*, which keeps the movement input for something else to use, such as a cart the player steers.
- **Shared keys**: the *Yield To Interaction* trigger (`UKzInputTrigger_YieldToInteraction`) lets an action share its key with interaction, such as an attack: presses that begin with something focused belong to interaction. Without *Yield When Blocked*, and with *Usable Interaction* (`UKzInputTrigger_UsableInteraction`) on the interaction's mapping, a press next to something blocked is the action's alone.

### Capabilities & Abilities

- **Capabilities** answer "can this actor do X" with a `Capability.*` tag. A **`UKzCapabilitySet`** (data asset, with a `ParentSet` to extend another) maps each capability to the ability, level, source object and input profiles that implement it, and whether it is granted by default. An empty ability is valid: the actor can do the thing without one.
- **`UKzCapabilityComponent`** grants and revokes capabilities on the authority and is meant to be the only thing that grants abilities, so the tag, the ability and the keys never drift apart. Equipment slots and equipped items grant capabilities while held. ScriptableFramework: *Grant Capability* task, *Has Capability* condition.
- **`UKzAbilitySystemComponent`**: routes tagged input into abilities, supports cancel triggers, and keeps the guard state of the Block ability.
- **`UKzGameplayAbility`**: binds input tags with a policy per tag (`None`, `ListenOnly`, `ActivateAndListen`, `TriggerEvent`). Ready-made subclasses, `UKzGameplayAbility_*`: `Jump`, `Strafe` (twin-stick facing with an analog input), `Interact` (walks to the interaction spot first), `CancelInteraction` (`Input.Cancel`: stops that walk or lets go of a cancelable interaction), `Interaction` (lasts exactly as long as its interaction), `InteractionAction`, `Animation` (taunts, dodges), `Combo`, `Block` and `HitReaction`.
- **Ability tasks**: `AbilityTask_WaitInputTag` (which of the ability's inputs arrived), `AbilityTask_WaitInteractionEnded`, `AbilityTask_MoveToLocationUsingInput`, `AbilityTask_MoveToLocationAndRotation` and `AbilityTask_MatchRotation`.
- **Gameplay event and effect notifies**: *Send Gameplay Event* and *Gameplay Event State* send events to the owner's ability system from animations; *Apply Gameplay Effect* and *Gameplay Effect Window* apply an effect to it with its Set By Caller values, the window removing it as it closes. Each value is a `FKzFloatRange` (KzLib): a random one between its Min and Max on every application, fixed when the two match.

### Interaction

- **`UKzInteractorComponent`** (on the player or an AI): scans at `ScanRate`, filters candidates with a Scriptable Requirement and picks its focus with a target scoring profile. Fires *On Interact Blocked* with the reason when the focus cannot be used.
- **`UKzInteractableComponent`** (a KzLib shape component): a *Prompt Text* filled by its handlers (`GetPromptArguments`; an item fills `{Item}` with its display name), *Rules* that hide or block it with a reason, a *Nearby Margin* that tells interactors it is near before it can be used, maximum interactors, an interaction spot (fixed, or on the side nearest each interactor), an approach angle, and automatic interactions. What it does is data: *Interaction Action*, *While Action* and *End Action*, plus repeatable *Actions* (`FKzInteractionAction`) played by `UKzGameplayAbility_InteractionAction`. With *End With Interaction Action*, the interaction lasts as long as its action, such as a conversation or a cinematic.
- **`UKzInteractableGroupComponent`**: several interactables of one actor that behave as one, sharing rules, actions and events.
- **`UKzInteractionSubsystem`**: owns every live interaction (`FKzInteraction`, by `FKzInteractionHandle`) and the spatial index of interactables (KzLib's `Kz::TSpatialRegistry`). An interaction is `Ignored`, `Completed` or `Continuous`; anyone may end it, and everyone hears it.
- **`UKzTransportableComponent`**: one or more characters lift the actor or drag it along the floor together, their movement input turned into its move (*Input Capture*). Its mass against their strength decides which: lifted when they are strong enough, it stops simulating and they bear its weight, shared by strength; otherwise it goes on simulating and they drag it as hard as they are strong. A lone holder carries a light one in front. Its centre of mass is lowered so it rights itself, its holders have `State.Transporting`, and `Input.Cancel` lets go.
- **`IKzInteractableInterface`**: how other components answer an interaction, such as the item component picking up its item. ScriptableFramework: *Interaction Action Running* condition.

### Items, Inventory & Equipment

- **`UKzItemDefinition`** (data asset): display name, description, icon, the world actor class, item tags and **fragments** (`UKzItemFragment`): *Storable*, *Equippable*, *Initial Stats*, *Melee Weapon*, *Defense*, *Mass* (what it weighs on whoever carries it) and *Database* (the item's own tables of montages, sounds and looks). A fragment can require others (`GetRequiredFragments`), and fragments implementing `IKzEquipListener` hear their item being equipped or put away.
- **`FKzItemInstance`**: a live item, with quantity, dynamic stats and its actor, replicated as a FastArray.
- **`UKzItemComponent`**: makes any actor a pickable item and routes the pickup to the interactor's inventory or equipment. An item can be held by several holders, up to its Equippable's `MaxHolders`.
- **`UKzInventoryComponent`**: replicated inventory with capacity and stacking. ScriptableFramework: *Grant Item* task.
- **`UKzEquipmentComponent`** + **`UKzEquipmentLayout`** (data asset with `ParentLayout` inheritance and slot aliases): slots by `Equipment.Slot.*` tag, attach sockets, capabilities and tags granted per slot and per fragment, replicated per slot. Items spawn as their actor or as a mesh, can be stowed in another slot and drawn back (*Stow Item* notify and task), and equipped from Blueprint or with the *Equip Item* task.

### Animation

- **`UKzAnimInstance`**: parent for Anim Blueprints with the owner's movement, plus its tags, component values and database assets copied into variables; the database assets are asked for again whenever the owner's tags change.
- **`UKzAnimLayerComponent`**: links animation layers through a priority stack that falls back to the previous layer when one is removed. ScriptableFramework: *Link Anim Layers* and *Link Anim Layers (By Query)*.
- **`UKzAnimationSource`**: how something is animated, as data shared by everyone who plays it: *Montage*, *Montage (By Query)* (picked from the item's or the character's database), and *Limbic Action* with the Limbic integration. Attacks, animation abilities and death use it.
- **`UKzAnimationNotifyState`**: notify states routed to the play that fired them, with times in seconds or in frames (`FKzAnimTime`).
- **Kz Look At** anim node (`FKzAnimNode_LookAt`): turns a chain of bones (such as spine, neck and head) to a world point, each by its weight, and rolls them upright as they turn, so a tilted pose still looks at its target. *Max Angle* caps how far the head turns from where the animation has it. Fed by a `UKzLookAtComponent`'s `Location` and `Alpha`.
- **Notifies**: *Footstep* (a local gameplay cue on the ground's physical material, so a `UKzGameplayCueNotify_Burst` picks sound, particles and decal by surface), *Effort* and *Stow Item*.

### Combos

- **`UKzComboGraph`** (*Combo* asset, on KzLib's graph framework): which attack follows which, by the input pressed and whether the attack hit. One Entry per input; nodes *Attack*, *Switch on Window*, *Branch on Hit* and *Switch on Tags* (such as attacking from a block). An attack (`FKzComboNode_Attack`) has its animation source, damage multiplier, attack tags, effects on whoever it hits (as its Hit Windows do), hitboxes, facing, hit stop and slow motion on hit and on kill, and its cues.
- **Targeting**: attacks pick among the targets of the user's `Sensor.Targeting` sensor, inside a shape (the sensor's or the attack's own) turned to the direction pressed, ranked by the combo's `TargetScoring` or else the closest, and turn to them at `TurnRate`. An AI's attacks look where it faces. An attack without *Use Target* goes straight ahead instead.
- **`UKzComboInstance`**: one play of a combo. It plays each attack, sweeps its hitboxes, and chains the next one on a press inside a *Combo Window* or a moment before it opens. The combo ability, an AI or a Blueprint drives it.
- **`UKzGameplayAbility_Combo`**: plays the combo of the *Melee Weapon* in a slot or, without one, the combo it was granted with, so one ability serves every character.
- **Animation windows**: *Hit Window*, *Combo Window*, *Cancel Window*, *Warp Window*, *Move Window*, *Knockback Window*, *Rotation Window*, *Tag Window* (such as `State.Invulnerable` on a dodge), *Loop Window* (repeats while the character has its tags, such as a stun), *Collision Window*, *Input Block Window* and *Slow Motion Window*.
- **Damage**: the *Melee Weapon* fragment holds the combo, base damage and damage effect. The effect's execution, `UKzDamageExecution` (*Kz Damage*), takes the hit's damage off the target's health, less its Damage Reduction, and off its Poise.
- **Attributes**: `UKzHealthSet` (Health, MaxHealth and the Damage meta attribute) and `UKzCombatSet` (Damage Reduction, Poise, MaxPoise), on every `AKzCharacter`. An effect that gives `State.SuperArmor` and raises MaxPoise, such as through a *Gameplay Effect Window* with `Data.Poise`, fills Poise; damage that empties it removes those effects, so the hit that does makes the character react.

### Hits & Defense

- **Outcomes** (`EKzHitResult`): `Ignored`, `Parried`, `Blocked`, `GuardBroken` and `Hit`, with attack tags `Attack.GuardBreak`, `Attack.Unblockable` and `Attack.Undodgeable`, and `State.SuperArmor` for those who hold steady.
- **`UKzItemFragment_Defense`**: an item its holder defends with, such as a shield: block angle, a guard that wears down, recovers and breaks for a while, a parry window and angle, and cues and hit stops for blocks and parries.
- **`UKzGameplayAbility_Block`**: raises the guard while its input is held (`State.Blocking`), parries as it is let go or as it goes up (`State.Parrying`), with an animation and an effect on a parry, such as a while of `State.Invulnerable`, and lowers slowly so pressing over and over doesn't parry every time.
- **`UKzGameplayAbility_HitReaction`**: triggered by the reaction events hits send; picks its animation by reaction, attack tags and the side the blow comes from, turns to it, and is pushed by a *Knockback Window*. An effect per reaction gets the Set By Caller values the Hit Window sends, such as how long a *Loop Window* holds a knockdown. A **`UKzReactionDirections`** asset (*Reaction Directions*) as its Source Object in a capability set overrides, value by value, the sides a blow comes in from, how far and how fast the avatar turns, and which reactions face whoever caused them: one ability for every character, such as one that only reacts from the front or the back. The Hit Window gives each one as a range, and every target gets its own random value.
- **`UKzCombatSettings`** (**Project Settings → Plugins → Kz Combat**): friendly fire, the hit directions attacks pick by `HitDirection.*` tag, how hits shake meshes, and the default combat config.
- **`UKzGameplayCueNotify_Burst`** (*Kz Burst*): a GCN Burst that can also shake the mesh of the actor it plays on, such as a body taking a hit (`UKzMeshShakeSubsystem`), and turn its decal to where the instigator faces.

### Time Stop

- **`UKzTimeStop`** (data asset): how long, along which curve and between which speeds (Time Dilation, frozen to normal by default), after which delay, and whether each impact sets it off again. **Affects** picks who slows down: the Instigator, the Receivers and Everyone Else, in any mix. Without Everyone Else it holds those picked while the world goes on; with it, the whole game slows down, the camera aside, and those left out keep their speed. **Except** leaves at their own pace the things with a clock of their own, by `Time.*` tag, such as `Time.MeshShake` for a body that still shakes while frozen. **Cancelable By** lets go of whoever activates a matching ability.
- Set per attack on hit and on kill, and per Defense item on block and parry (`FKzTimeStops`, with an optional duration override shown beside the asset), or with a *Slow Motion Window*.
- **`UKzTimeDilationSubsystem`**: overlapping requests keep the slowest, and each actor or the world gets its own dilation back once they all run out. The timed Gameplay Effects of an actor it slows or spares count their time as the actor does. Things with a clock of their own, such as a mesh shake, ask it for their speed by `Time.*` tag.

### Sense & Targeting

- **`UKzSensableComponent`**: registers its actor with the **`UKzSpatialSenseSubsystem`** (KzLib's `Kz::TSpatialRegistry`) as a point or a shape. On a pawn, its sense tags include `Character.Player` while a player drives it.
- **`UKzSensorComponent`** (a KzLib shape component): scans every `ScanInterval` with a tag query and a Scriptable Requirement, and fires begin and end events. Tagged by purpose: `Sensor.Perception` (what a character sees), `Sensor.Targeting` (combos), `Sensor.Checkpoint`, `Sensor.Encounter`, `Sensor.Spawn`.
- **Target scoring**: `FKzTargetScoringProfile`, weighted `UKzTargetScorer`s with optional curves: *Distance*, *Angle* and *Facing*. Used by the interactor and by combo targeting; `UKzTargetScoringLibrary` evaluates it anywhere.

### Factions

- **`UKzFactionSettings`** (**Project Settings → Plugins → Kz Factions**): how factions (gameplay tags) see each other by default, `Friendly`, `Neutral` or `Hostile`, the same both ways.
- **`UKzFactionComponent`**: on a controller it gives its faction to the pawn it drives, so the same character is an ally or an enemy by who drives it; on any other actor, the faction of an actor nobody drives and that instance's exceptions.
- **`UKzFactionLibrary`** puts both together; the *Attitude* condition asks it from ScriptableFramework.

### AI

The `KzAI` module drives pawns through the same input, abilities and combos as players.

- **`AKzAIController`**: runs a StateTree, usually the one the pawn's *On Possessed By AI* action gives it, and carries a faction component. While it drives a pawn, the pawn's `Sensor.Perception` sensor scans and the tree hears what enters and leaves it (`AI.Sense.Begin`, `AI.Sense.End`).
- **StateTree**: `UKzStateTreeComponent` with the *KzAI Schema* (`UKzStateTreeSchema`), which brings the pawn's steering and perception sensor into the context. Tasks: *Find Target* (by attitude), *Engage Target*, *Find Engagement Point*, *Take Attack*, *Press Input*, *Set Focus*, *Choose Move Around Target*, *Move Around Target*, *Set Movement Mode*, *Set Avoidance Weight*, *Push Steering Behaviors*, *Push Steering Profile* and *Shuffle Bag Draw*. Conditions: *Has Attack*, *Engagement*, *Actor Has Gameplay Tags*, *Actor Matches Tag Query* and *Gameplay Tag Compare*.
- **`UKzPathFollowingComponent`**: follows paths through the pawn's `Move` input, so input blocks, walk speeds and acceleration apply to AIs too.
- **Steering**: `UKzSteeringComponent` evaluates layers of steering behaviors by priority (*Seek*, *Flee*, *Arrive*, *Wander Area*, *Flocking*, *Collision Avoidance*, *Obstacle Avoidance (Environment)*, *Follow Spline*), from inline lists or a `UKzSteeringProfile`; `UKzSteeringLibrary` has the forces and `AKzSteeringCharacter` is a lightweight agent.
- **Attack tickets**: the **`UKzCombatSubsystem`** groups attackers in combats (`UKzCombat`, `UKzCombatant`) that share a pool of tickets and hand out attacks as their **`UKzCombatConfig`** says. An **`UKzAttackSet`** lists the attacks a kind of enemy can be given, with their ticket cost, cooldowns, the engagement areas they are made from and the inputs that make them; the tree takes them with *Has Attack* and *Take Attack*.
- **Engagement**: **`UKzEngagementComponent`** places attackers around its owner in rings split into sectors, from an **`UKzEngagementConfig`**. Places are only where an attacker can stand: on navmesh its owner can walk to and inside the attacker's combat area, if any. It is passive, so every character can carry one and be surrounded, whoever drives it.

### Encounters & Spawning

- **`AKzEncounter`** / **`UKzEncounterComponent`**: a fight in one place, with initial enemies and waves that come through spawn points, fighting in a combat of their own with their own combat and engagement configs. It starts on its `Sensor.Encounter` sensor, when one of its enemies engages, or from the *Start Encounter* task or Blueprint; it ends when every enemy is defeated, when *End When* is met, or from Blueprint. *Start Action*, *End Action*, a maximum alive, and limits that are only on while it is active. With *Use Combat Area*, a closed spline bounds where its enemies place themselves. With a save component, an ended encounter stays ended.
- **Encounter conditions**: *Encounter Defeated*, *Encounter Time*, *Encounter Waves*, *Encounter Alive* and *Encounter Attribute*, for its waves' *Start When* and its *End When*.
- **`UKzSpawnComponent`** / **`AKzSpawnPoint`**: spawn actors, new or from KzLib's actor pool, standing on the ground; they look for room within a search radius, optionally on the navmesh, and retry. `UKzSpawnLibrary` adds the latent *Spawn At Point*.

### Camera

- **`UKzCameraRigComponent`**: drives the camera under it with **camera modules** (`UKzCameraModule`) run by stage: *Dead Zone*, *Look Ahead*, *Limits*, *Lag*, *Spline Offset*, *Follow*, *Arm*, *Pan*, *Position Offset*, *Look At*, *Rotation Limit*, *Rotation Offset*, *Field Of View* and *Depth Of Field*. A spline follower in Driven mode on the actor hangs the camera from a spline. It runs in the editor as a preview.
- **`UKzCameraProfile`** (data asset): a preset of modules that a rig or a layer takes under its own.
- **Layers**: **`AKzCameraVolume`** (blending in space or in time), **`AKzCameraMarker`** (crossing a point of the spline) and Blueprint (`PushLayer` / `PopLayer`) add modules on top; a module replaces the one of its kind below it.
- **`UKzCameraDirector`**: chooses the camera the first local player sees and keeps rigs awake only while in view. **`AKzCameraZone`** picks the camera for whoever is inside, and the *Switch To Camera* task shows any camera with a blend, or holds it over the zones, by priority, until it is reverted. In the editor it previews through a KzLib Stand-In.
- **`AKzCameraLimit`**: a shape that keeps the focus of rigs with a *Limits* module out (`Block`) or in (`Confine`).
- **Shared view**: with several local players on one screen and no split screen, the others see the first player's camera.

### Lighting

The `KzLighting` module lights a level from data and blends looks on top.

- **`AKzLightingRig`**: one per world. Give it a profile and it lights the level with its sun, sky light, height fog, sky atmosphere and volumetric cloud, blending the layers on top by weight; post process settings blend through one post process component per profile in use. It runs in the editor as a preview, so profiles can be tuned live.
- **`UKzLightingProfile`** (data asset): lighting modules (*Sun*, *Sky Light*, *Height Fog*, *Sky Atmosphere*, *Volumetric Cloud*, *Material Parameters* for a material parameter collection) plus post process settings. A profile in a layer only changes the kinds it has.
- **Layers**: **`AKzLightingVolume`** (blending in space or in time, from the player's pawn or the camera), the *Set Lighting Profile* task, and the **Lighting track** for Level Sequences (`UKzLightingTrack`), whose overlapping sections crossfade.

### Cinematic Mode

- **`UKzCinematicSubsystem`**: what a cinematic or a conversation takes away from a player while it lasts (`FKzCinematicSettings`): *Hide Player* (the pawn and everything attached, with their animation, sounds and collision), *Block Input* (gameplay input only, UI keeps working) and *Hidden UI Layers*. Requests come by source and add up; when the last one goes, everything is back as it was.
- **`UKzCinematicModeSettings`** (**Project Settings → Plugins → Kz Cinematic Mode**): *Facts While Active*, held while a player is in cinematic mode.
- **Characters in a sequence**: an `AKzCharacter` bound as *Kz Character* (KzLib) acts in the scene with what it wears and carries (`State.Acting`). Its player and its AI let go of it, its abilities still work, its movement is off only while a Transform track places it, and it stays where the scene leaves it. *Takes Hits* lets combat hurt it meanwhile.
- **Play Cinematic task**: plays a Level Sequence with an *Enter* and an *Exit* (cut, blend or fade), in cinematic mode while it lasts.
- **Cinematic Mode task**: holds the mode while it runs, such as an interactable's *While Action*.

### Facts

Facts are gameplay tags with a count, kept and saved by KzLib's `UKzFactSubsystem`. KzGameplay puts them to work:

- **Conditions**: *Fact* (compare a count) and *Facts Match Query*. **Tasks**: *Add Fact*, *Set Fact*, *Remove Fact* and *Apply Fact Set*, each able to put the old counts back when reset.
- **`UKzFactWatcherComponent`**: how the world follows the story without a Level Blueprint. It runs its *Met Action* when its requirement becomes met and resets it when it stops being met, checked at begin play, after a load and whenever a fact changes.
- **Facts while active**: a combat holds its config's *Facts While Active*, and cinematic mode its own, while they last, for watchers to react to.

### Saves & Checkpoints

- **`UKzSaveSubsystem`**: save and load slots, rotating autosaves, the game in memory with *Revert To Last Save*, a profile slot shared by every game, slot headers (`UKzSaveHeader`, extendable) with an optional thumbnail, background writes with a `.bak` copy, versioning and per-user folders. Participants are the game instance, subsystems implementing KzLib's `IKzSaveParticipant` and registered objects. **Project Settings → Plugins → Kz Save** (`UKzSaveSettings`).
- **`UKzSaveComponent`**: saves its owner's `SaveGame` properties, of the actor, its components or some of them, and brings them back before `BeginPlay`. Actors are known by an editor-made id, a fixed name or as spawned; destroyed ones stay destroyed. ScriptableFramework: *Save Game* and *Forget Save Group* tasks; Blueprint: async *Save Game* and *Load Game*.
- **`AKzCheckpoint`**: where the player respawns; it activates on its `Sensor.Checkpoint` sensor or with *Activate*, becomes the current checkpoint, autosaves and runs its *Activation Action*.
- **`UKzCheckpointSubsystem`**: one way back for dying (*Restart From Checkpoint*), continuing from the menu (*Continue Game*) and jumping while developing (*Travel To Checkpoint*, optionally with the checkpoint's dev facts): fade out, open the map, wait for World Partition, run the *Respawn Action*, fade in. **Project Settings → Plugins → Kz Checkpoints** (`UKzCheckpointSettings`).

### World Tools

- **`AKzActionVolume`**: runs its action for each actor its sensor senses and resets it when the actor leaves, so a tag or a sequence lasts only while inside.
- **Tasks**: *Set Data Layer* (load, activate or unload a World Partition data layer) and *Set Enabled* (switch a KzLib toggleable actor, such as a camera limit, on or off).
- **`KzGroupSweep`**: C++ helpers that move a group of shapes horizontally as one body, sliding along what they hit.

### Local Co-op

- **`UKzLocalPlayersSubsystem`**: drop-in local co-op. A gamepad without a player joins by pressing one of the *Join Keys* (Start or A by default), and its pawn is the one a player who left behind, or a new one beside the first player. Never while the world is paused, which keeps the menus out. A player whose last device disconnects leaves, and its pawn stays where it is until someone joins again. The first player never leaves.
- **`UKzLocalPlayersSettings`** (**Project Settings → Plugins → Kz Local Players**): the GameModes where joining is on (empty turns it off), the maximum local players, the join keys and how far from the first player a new pawn appears.

### Debugging

- **Gameplay Debugger** categories: `KzInteraction`, `KzTargeting` (whom an attack would pick now) and `KzCombat`, on by default; `KzCamera`, `KzSave`, `KzFacts`, `KzInput` and `KzLookAt` (where the selected character's head looks, and its Max Yaw), off by default.
- **Console commands**: `kz.Checkpoint.List`, `kz.Checkpoint.Go`, `kz.Combat.DrawTickets`, `kz.Combat.GrantAttack`, `kz.Combo.DrawHitboxes`, `kz.Encounter.Draw`, `kz.Engagement.Draw`, `kz.Spawn.Draw`, `kz.Save.List`, `kz.Save.Save`, `kz.Save.Load`, `kz.Save.Revert` and `kz.Save.Delete`.
- **Log categories**: `LogKzSave`, `LogKzCheckpoint`, `LogKzEncounter`, `LogKzSpawn`, `LogKzLocalPlayers`, `LogKzCamera` and `LogKzAnim`.

### Editor Tooling

- **Content Browser**, under **KzLib**: *Gameplay* (Item, Equipment Layout, Capability Set), *Input* (Input Profile), *Combat* (Combo, Combat Config, Attack Set, Engagement Config, Time Stop, Reaction Directions), *Camera* (Camera Profile) and *Lighting* (Lighting Profile). Items, layouts, input profiles and capability sets open in KzLib's array asset editor, which shows layouts and capability sets with their inherited rows.
- **Combo editor**: the graph next to a viewport that plays the selected attack on a preview character holding a preview item, with its hitboxes (movable with a gizmo) and the trail they sweep, a timeline with the windows as bands, and a combo mode that chains the attacks from an Entry. Dropping an animation on the graph makes an attack that plays it.
- **Placement**: dropping an item definition in a level places its world actor.
- **Validators** for item definitions, input profiles and capability sets; **component visualizers** for engagement, spawn and encounter components; **details customizations** for hit directions, animation times, anim property mappings, faction settings and the lighting rig; the **Lighting track editor** for Sequencer.

### Limbic Integration

`KzGameplayLimbic` drives [Limbic](https://github.com/kirzo/Limbic) procedural animation from KzGameplay:

- **Limbic Pose** and **Limbic Pose (By Query)** item fragments: hold a Limbic pose while the item is equipped, such as both hands gripping a hose, blending in and out with it on every machine.
- **Limbic Action** and **Limbic Action (By Query)** animation sources: play a Limbic puppeteer once in a slot, as the animation of an attack or any other animation source user.
- `KzGameplayLimbicEditor` previews Limbic actions in the combo editor.

### KzUI Integration

`KzGameplayUI` shows KzGameplay in [KzUI](https://github.com/kirzo/KzUI) widgets:

- **Input Tag icons**: the *Input Tag* icon source (`FKzUIIconSource_InputTag`) and `{Input.Tag}` text tokens, such as `{Input.Interact}`, show the key of the action an input tag fires for the player now, through the input profiles of their pawn. `UKzGameplayUILibrary::SetInputIconTag` sets one on a `UKzInputIcon`.
- **`UKzInputKeysWidget`**: a row with the keys an input tag needs, the ones its chords hold first, each on its own or, in the *Diamond* style, the face buttons lit together.
- **`UKzInteractionPromptWidget`**: the prompt of what the player's interactor focuses, over it or at a fixed point of the screen, greyed while only nearby, with a look and a sound per blocking reason and *On Blocked Press* for a press on what is blocked.
- **`UKzAttributeBarWidget`**: a bar for a gameplay attribute of the player's pawn over its maximum, such as health, that follows the player to every pawn they possess.
- **`UKzSaveIndicatorWidget`**: shows while the game saves, for at least a minimum time.
- **HUD**: hides on a `KzHUD` the *Hidden UI Layers* of a player's cinematic mode, and adds the *Hide UI Layers* task, which shows them again on reset with *Revert On Reset*.

### KzDialogue Integration

`KzGameplayDialogue` puts [KzDialogue](https://github.com/kirzo/KzDialogue) dialogues in the world:

- **`AKzInteractiveDialogue`**: plays a line, an asset, a graph or a sequence, or only runs an action, when the player interacts with it, enters its shape or something starts it. Its *Contents* are tried in order, each with its condition, how many times it plays and whether it is cinematic, so a scene the first time and a comment after it are two entries.
- **Around it**: *Available When* hides or blocks it with a reason, *Start Action* is undone when it ends, and *End Action* runs however it ends, with whether it completed, whether it was the first time, the result and the graph's Exit. It can make the player walk to a spot first, cool down, be cut when the player leaves, and resume a graph that was cut. What was played is saved.
- **Safe to place**: the channel, the priority, the rules, the prompt and the hidden UI layers are only set in a Blueprint child, and its components are read-only on a placed copy.
- **Start Interactive Dialogue** task: starts one from any Scriptable Action.

---

## Requirements

- **Unreal Engine 5.9** with a C++-enabled project. The `5.7` branch keeps the version for 5.7.
- **KzGameplay** needs **[KzLib](https://github.com/kirzo/KzLib)** and **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**, plus these engine plugins, enabled through its `.uplugin`: `EnhancedInput`, `GameplayAbilities`, `GameplayTagsEditor`, `StateTree`, `GameplayStateTree` and `PropertyBindingUtils`.
- **KzGameplayLimbic** (optional) needs **KzGameplay** and **[Limbic](https://github.com/kirzo/Limbic)**.
- **KzGameplayUI** (optional) needs **KzGameplay**, **[KzUI](https://github.com/kirzo/KzUI)**, **ScriptableFramework** and `GameplayAbilities`.
- **KzGameplayDialogue** (optional) needs **KzGameplay**, **[KzDialogue](https://github.com/kirzo/KzDialogue)**, **KzLib** and **ScriptableFramework**.

---

## Installation

```bash
cd <YourProject>/Plugins
git clone https://github.com/kirzo/KzLib.git
git clone https://github.com/kirzo/ScriptableFramework.git
git clone https://github.com/kirzo/KzGameplay.git

# Only for the integrations you enable
git clone https://github.com/kirzo/Limbic.git
git clone https://github.com/kirzo/KzUI.git
git clone https://github.com/kirzo/KzDialogue.git
```

1. Right-click your `.uproject` → **Generate Visual Studio project files**.
2. Build and launch. KzGameplay is enabled by default; enable **KzGameplay - Limbic Integration**, **KzGameplay - KzUI Integration** and **KzGameplay - KzDialogue Integration** in **Edit → Plugins** if you need them.
3. To use the C++ types from your game module, add the modules you use to your `*.Build.cs`: `"KzGameplay"`, and `"KzAI"`, `"KzLighting"`, `"KzGameplayLimbic"`, `"KzGameplayUI"` or `"KzGameplayDialogue"` as needed. Pure Blueprint usage needs no module changes.

---

## Repository Layout

```
KzGameplay/                              # Repo root
├── KzGameplay/                          # Core plugin
│   ├── KzGameplay.uplugin
│   ├── Content/EditorResources/         # Editor sprites of the placeable actors
│   ├── Resources/                       # Plugin icon, class icons and sprites
│   └── Source/
│       ├── KzGameplay/                  # Runtime module
│       │   ├── Public/
│       │   │   ├── Abilities/           # ASC, base ability, abilities, ability tasks, event and effect notifies
│       │   │   ├── Animation/           # Anim instance, anim layers, animation sources, notifies
│       │   │   ├── Camera/              # Rig, modules, profiles, director, zones, volumes, markers, limits
│       │   │   ├── Capabilities/        # Capability component and sets
│       │   │   ├── Characters/          # KzCharacter, breathing
│       │   │   ├── Checkpoint/          # Checkpoint actor, subsystem, settings, tasks
│       │   │   ├── Cinematics/          # Cinematic mode
│       │   │   ├── Collision/           # Group sweeps
│       │   │   ├── Combat/              # Combos, notify windows, hit stop, slow motion, combat settings
│       │   │   ├── Equipment/           # Equipment component and layouts
│       │   │   ├── Factions/            # Faction component, library, settings
│       │   │   ├── Facts/               # Fact conditions and tasks, Fact Watcher
│       │   │   ├── Framework/           # Game mode and player controller
│       │   │   ├── Input/               # Input handler, profiles, modifiers, triggers
│       │   │   ├── Interaction/         # Interactor, interactables, interaction subsystem
│       │   │   ├── Inventory/           # Inventory component
│       │   │   ├── Items/               # Item definition, fragments, instances, item component
│       │   │   ├── LocalPlayers/        # Drop-in local co-op
│       │   │   ├── Save/                # Save subsystem, save component, slots, tasks
│       │   │   ├── Scoring/             # Target scoring profiles and scorers
│       │   │   ├── Sensors/             # Sensor, sensable, spatial sense subsystem
│       │   │   ├── Spawning/            # Spawn component and spawn point
│       │   │   └── World/               # Action Volume, world tasks
│       │   └── Private/                 # Implementations and Gameplay Debugger categories
│       ├── KzAI/                        # Runtime module: AI
│       │   └── Public/                  # Combat, Encounter, Engagement, Navigation, StateTree, Steering
│       ├── KzLighting/                  # Runtime module: lighting rig, profiles, volumes, Sequencer track
│       ├── KzGameplayUncooked/          # UncookedOnly module: graph nodes
│       └── KzGameplayEditor/            # Editor module
├── KzGameplayLimbic/                    # Limbic integration plugin
│   ├── KzGameplayLimbic.uplugin
│   └── Source/
│       ├── KzGameplayLimbic/            # Limbic Pose fragments, Limbic Action animation sources
│       └── KzGameplayLimbicEditor/      # Limbic action preview
├── KzGameplayUI/                        # KzUI integration plugin
│   ├── KzGameplayUI.uplugin
│   └── Source/KzGameplayUI/             # Input Tag icons, prompts, attribute bars, save indicator, HUD tasks
├── KzGameplayDialogue/                  # KzDialogue integration plugin
│   ├── KzGameplayDialogue.uplugin
│   └── Source/KzGameplayDialogue/       # Interactive Dialogue actor and its task
├── LICENSE                              # MIT
└── README.md
```

---

## Related Projects

- **[KzLib](https://github.com/kirzo/KzLib)**: the utility library KzGameplay builds on.
- **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**: the data-driven actions, conditions and requirements every system here is configured with.
- **[KzUI](https://github.com/kirzo/KzUI)**: the UMG framework the KzUI integration shows KzGameplay in.
- **[Limbic](https://github.com/kirzo/Limbic)**: procedural, IK-driven character animation, used by the Limbic integration.

---

## Contributing

Contributions are welcome! If you'd like to help:

1. Fork the repository.
2. Create a feature branch: `git checkout -b feature/my-feature`.
3. Commit with clear messages and follow the existing code style (Unreal/Epic C++ conventions).
4. Open a Pull Request describing **what** changed and **why**.

For larger changes please open an issue first so we can align on direction before you invest time in the implementation.

---

## License

KzGameplay is released under the **MIT License**. See [LICENSE](LICENSE) for the full text.

You are free to use it in commercial and non-commercial projects.

---

## Author

Built and maintained by **[Kirzo](https://kirzo.dev/)**.

- 🌐 Website: [kirzo.dev](https://kirzo.dev/)
- 🐙 GitHub: [@kirzo](https://github.com/kirzo)

If KzGameplay helps your project, consider giving the repository a ⭐. It really helps visibility.