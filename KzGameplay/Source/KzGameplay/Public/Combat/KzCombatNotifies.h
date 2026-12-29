// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/KzAnimationNotifyState.h"
#include "Combat/KzCombatTypes.h"
#include "Curves/CurveFloat.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "Math/Interval.h"
#include "KzCombatNotifies.generated.h"

/** While it lasts, the attack's hitboxes hit, each target once. */
UCLASS(meta = (DisplayName = "Hit Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_HitWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_HitWindow();

	/** How the target reacts, such as a stronger stagger for a heavy blow. None is Reaction.Hit. */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (Categories = "Reaction"))
	FGameplayTag Reaction;

	/**
	 * Set By Caller values for the effect the target's reaction applies, by its Hit Reaction's Effects, such as Data.Duration for how long it stays down.
	 * Each target gets a random one in each range.
	 */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (Categories = "Data", ForceInlineRow))
	TMap<FGameplayTag, FKzFloatRange> ReactionMagnitudes;

	/** Which way the blow travels, which the target's reaction follows: the side it staggers from, how it turns, and where it is pushed. */
	UPROPERTY(EditAnywhere, Category = "Hit Window")
	FKzHitDirection Direction;

	/** How hard it pushes, as a multiplier on the Knockback Window of the target's reaction, such as 2 for a heavy blow. */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (ClampMin = "0"))
	float Knockback = 1.0f;

	/** This hit's share of the attack, as a multiplier on top of the attack's own, such as 0.3 for each of two quick cuts and 1 for the slash that ends them. */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (ClampMin = "0"))
	float DamageMultiplier = 1.0f;

	/** This hit wears a block down by Guard Damage rather than by the damage it would do, such as 1 so a guard of 3 breaks on the third. */
	UPROPERTY(EditAnywhere, Category = "Hit Window")
	bool bOwnGuardDamage = false;

	/** How much this hit wears a block down, against the Guard of the defending item. */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (ClampMin = "0", EditCondition = "bOwnGuardDamage", EditConditionHides))
	float GuardDamage = 1.0f;

	/**
	 * What the attacker gets when a defense stops this hit, by the Defend node's Defense, in place of that node's Attacker Reaction: Defense.Block to
	 * Reaction.Blocked to bounce off. None: it doesn't react, and its attack plays out.
	 */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (ForceInlineRow))
	TMap<FGameplayTag, FGameplayTag> AttackerReactions;

	/** Sent with this hit along with the attack's, for defenses and reactions: Attack.Unblockable, Attack.Undodgeable, Attack.GuardBreak. */
	UPROPERTY(EditAnywhere, Category = "Hit Window", meta = (Categories = "Attack"))
	FGameplayTagContainer AttackTags;

	/** Applied to the target when this hit lands, after the attack's, such as a poison. */
	UPROPERTY(EditAnywhere, Category = "Hit Window")
	TArray<FKzEffectApplication> Effects;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void PostLoad() override;

private:
	UPROPERTY()
	bool bOwnBlockedReaction_DEPRECATED = false;

	UPROPERTY()
	FGameplayTag BlockedReaction_DEPRECATED;
};

/** While it lasts, a press chains the next attack. */
UCLASS(meta = (DisplayName = "Combo Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_ComboWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_ComboWindow();

	/** Names the window, for a Switch on Window to lead a press in it its own way, such as a late, well-timed press to a stronger attack. */
	UPROPERTY(EditAnywhere, Category = "Combo Window", meta = (Categories = "Combo.Window"))
	FGameplayTag Window;

	/**
	 * How long before it opens a press is kept, to chain as soon as it opens. Never from before the Combo Windows ahead of it close. Zero takes
	 * only presses inside it.
	 */
	UPROPERTY(EditAnywhere, Category = "Combo Window")
	FKzAnimTime InputBuffer = FKzAnimTime(2.0f, EKzAnimTimeUnit::Frames);

	/** The Input Buffer takes presses during, or before, the Hit Windows ahead of it. Off, it starts once they close. */
	UPROPERTY(EditAnywhere, Category = "Combo Window")
	bool bBufferDuringHitWindows = true;

	/** InputBuffer in seconds, frames counting at the frame rate of the animation it is in. */
	float GetInputBuffer() const;

	virtual FString GetNotifyName_Implementation() const override;
};

/** While it lasts, the action can be cut: by abilities, such as a dodge, by moving, or both. A montage can have one of each, open at different times. */
UCLASS(meta = (DisplayName = "Cancel Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_CancelWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_CancelWindow();

	/** The abilities in Cancelable By of the combo or animation ability playing it may cut it, such as a dodge an attack or an attack a dodge. */
	UPROPERTY(EditAnywhere, Category = "Cancel Window")
	bool bAbilities = true;

	/**
	 * How long before it opens a press of an ability it lets in is kept, to cut as soon as it opens. Not from before the action started: a new
	 * ability lets go of what was pressed. Moving needs none, since the stick is held.
	 */
	UPROPERTY(EditAnywhere, Category = "Cancel Window", meta = (EditCondition = "bAbilities"))
	FKzAnimTime InputBuffer = FKzAnimTime(2.0f, EKzAnimTimeUnit::Frames);

	/** Moving the stick stops the montage, and the action playing it ends, so the character walks off. Works in any montage, and even while Input.Move is blocked. */
	UPROPERTY(EditAnywhere, Category = "Cancel Window")
	bool bMovement = false;

	/** InputBuffer in seconds, frames counting at the frame rate of the animation it is in. */
	float GetInputBuffer() const;

	/** Tries again the press Owner's blocked abilities left within InputBuffer, once the ability playing the window has let them in. */
	void ReplayInput(const AActor* Owner) const;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/** What a window that moves its owner does with the pawns in its way. Walls stop it all the same. */
UENUM(BlueprintType)
enum class EKzPawnsInTheWay : uint8
{
	/** They stop it, as walls do. */
	Block,

	/** It goes through them as if they weren't there. Hitboxes still find them. */
	PassThrough,

	/** It keeps going and moves each to the side of its path it is on, but for those passing through pawns themselves, as in a dodge. */
	PushAside
};

/**
 * A window that moves the mesh's owner over its length, at the speed its Speed Curve gives along it, and with a Height lifts it off the ground along
 * its Height Curve: flying meanwhile, with Input.Move ignored, and falling from wherever it is left. In animation time, so a hit stop holds it in the air.
 */
UCLASS(Abstract)
class KZGAMEPLAY_API UKzAnimNotifyState_Displacement : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	/**
	 * Shapes the speed over the window, 0 to 1 on X, such as a strong start that slows down; the window still covers its whole distance. Without
	 * keys, an even speed.
	 */
	UPROPERTY(EditAnywhere, Category = "Movement")
	FRuntimeFloatCurve SpeedCurve;

	/** How high it lifts the mesh's owner, in centimeters: each time the window opens, somewhere between Min and Max. Zero stays on the ground. */
	UPROPERTY(EditAnywhere, Category = "Movement", meta = (DisplayName = "Height"))
	FFloatInterval HeightRange = FFloatInterval(0.0f, 0.0f);

	/**
	 * The height along the window, X from 0 to 1 through it, Y from 0, the ground, to 1, the Height picked: the peak where it reaches 1. Without
	 * keys, up and back down evenly, the peak halfway. Ending above 0, it falls from there.
	 */
	UPROPERTY(EditAnywhere, Category = "Movement")
	FRuntimeFloatCurve HeightCurve;

	/**
	 * Share of the speed it came with that adds to the window's, along the way it faces, such as a dodge that goes farther out of a sprint. 0 brakes
	 * as usual. Only characters with Kz movement.
	 */
	UPROPERTY(EditAnywhere, Category = "Carry Speed", meta = (DisplayName = "In", ClampMin = "0"))
	float SpeedIn = 0.0f;

	/** Share of the speed it came with that it has again if it moves right after the window, instead of from a standstill. Only characters with Kz movement. */
	UPROPERTY(EditAnywhere, Category = "Carry Speed", meta = (DisplayName = "Out", ClampMin = "0"))
	float SpeedOut = 0.0f;

	/** What becomes of the pawns in its way, friends included. */
	UPROPERTY(EditAnywhere, Category = "Movement")
	EKzPawnsInTheWay PawnsInTheWay = EKzPawnsInTheWay::Block;

	/**
	 * How each pawn it pushes aside reacts, once per window. Only those a hit would land on: not friends, nor who is invulnerable or defends. None:
	 * it is only moved.
	 */
	UPROPERTY(EditAnywhere, Category = "Movement", meta = (Categories = "Reaction", EditCondition = "PawnsInTheWay == EKzPawnsInTheWay::PushAside", EditConditionHides))
	FGameplayTag PushReaction;

	/** The share of the window's distance between From and To, fractions of the window. */
	float GetShare(float From, float To) const;

	/** The Height Curve at Time, a fraction of the window. */
	float GetHeightAt(float Time) const;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

protected:
	/** Name, and Pawns In The Way unless they stop it. */
	FString AddPawnsInTheWay(const FString& Name) const;

	/** The share of the distance this tick covers, by how far into the window the mesh is, in animation time. */
	float TickShare(const USkeletalMeshComponent* MeshComp, float FrameDeltaTime, float Duration) const;

	/** Times the Height picked, such as the Knockback of the hit reacted to. */
	virtual float GetHeightScale(const AActor& Owner) const { return 1.0f; }
};

/** While it lasts, the attacker closes in on its target, or steps forward without one, along an arc if it has a Height. */
UCLASS(meta = (DisplayName = "Warp Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_WarpWindow : public UKzAnimNotifyState_Displacement
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_WarpWindow();

	virtual void PostLoad() override;

	/** The gap left between attacker and target. A target already closer is not approached. */
	UPROPERTY(EditAnywhere, Category = "Warp Window", meta = (ClampMin = "0", Units = "Centimeters"))
	float StopDistance = 50.0f;

	/** The farthest the window moves the attacker. */
	UPROPERTY(EditAnywhere, Category = "Warp Window", meta = (ClampMin = "0", Units = "Centimeters"))
	float MaxDistance = 400.0f;

	/** How far the window moves the attacker forward when there is no target. */
	UPROPERTY(EditAnywhere, Category = "Warp Window", meta = (ClampMin = "0", Units = "Centimeters"))
	float FallbackDistance = 100.0f;

private:
	/** Windows saved with a single height, before the range: PostLoad gives it to both ends. */
	UPROPERTY()
	float Height_DEPRECATED = -1.0f;
};

/**
 * While it lasts, the mesh's owner has these tags, such as State.Invulnerable on a dodge. Works in any animation, with or without an animation source.
 */
UCLASS(meta = (DisplayName = "Tag Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_TagWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_TagWindow();

	UPROPERTY(EditAnywhere, Category = "Tag Window")
	FGameplayTagContainer Tags;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/**
 * While the mesh's owner has any of these tags, the montage goes back to the window's start each time it reaches its end, such as a stun held for as
 * long as State.Stunned lasts; once they are gone, it plays on. Only in game, and only on the montage's own notify tracks.
 */
UCLASS(meta = (DisplayName = "Loop Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_LoopWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Loop Window")
	FGameplayTagContainer Tags;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/**
 * While it lasts, the mesh's owner is pushed along the ground the way the blow it reacts to travels, a Distance picked when it opens times that hit's
 * Knockback, spread over the window. Outside a reaction it is pushed straight back. Walls stop it.
 */
UCLASS(meta = (DisplayName = "Knockback Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_KnockbackWindow : public UKzAnimNotifyState_Displacement
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_KnockbackWindow();

	/** How far a hit with Knockback 1 pushes over the whole window, in centimeters: each time the window opens, somewhere between Min and Max. */
	UPROPERTY(EditAnywhere, Category = "Knockback Window", meta = (DisplayName = "Distance"))
	FFloatInterval DistanceRange = FFloatInterval(45.0f, 55.0f);

	virtual void PostLoad() override;
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

protected:
	/** The hit's Knockback lifts it higher too, as it pushes it farther. */
	virtual float GetHeightScale(const AActor& Owner) const override;

private:
	/** Windows saved with a single distance, before the range: PostLoad gives it to both ends. */
	UPROPERTY()
	float Distance_DEPRECATED = -1.0f;
};

/** While it lasts, the mesh's owner moves Distance forward, spread over the window, so any montage can step without root motion. Walls stop it. */
UCLASS(meta = (DisplayName = "Move Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_MoveWindow : public UKzAnimNotifyState_Displacement
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_MoveWindow();

	/** How far it moves over the whole window. Negative steps back. */
	UPROPERTY(EditAnywhere, Category = "Move Window", meta = (Units = "Centimeters"))
	float Distance = 100.0f;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/** While it lasts, the mesh's owner passes through these channels, such as Pawn so a dodge goes through enemies. Hitboxes still find it. */
UCLASS(meta = (DisplayName = "Collision Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_CollisionWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_CollisionWindow();

	/** What its root component, such as the capsule, ignores meanwhile. */
	UPROPERTY(EditAnywhere, Category = "Collision Window")
	TArray<TEnumAsByte<ECollisionChannel>> Channels;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/** Where a Rotation Window turns the mesh's owner to. */
UENUM(BlueprintType)
enum class EKzRotationTowards : uint8
{
	/** Where its move input points, even while Input.Move is blocked, such as to steer a dodge near its end. Works in any animation. */
	MoveInput,

	/**
	 * The target of its combo attack, or the direction pressed without one. An attack with any of these turns only while they last, instead of until
	 * its first Hit Window, such as to commit to a direction before a charge.
	 */
	Target
};

/** While it lasts, the mesh's owner turns. */
UCLASS(meta = (DisplayName = "Rotation Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_RotationWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_RotationWindow();

	UPROPERTY(EditAnywhere, Category = "Rotation Window")
	EKzRotationTowards Towards = EKzRotationTowards::MoveInput;

	/** How fast it turns; zero turns at once. */
	UPROPERTY(EditAnywhere, Category = "Rotation Window", meta = (ClampMin = "0", Units = "DegreesPerSecond"))
	float TurnRate = 180.0f;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/** While it lasts, the whole game slows down along its curve, the camera aside, such as to linger on a finishing blow. Only in game. */
UCLASS(meta = (DisplayName = "Slow Motion Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_SlowMotionWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_SlowMotionWindow();

	/** The game's speed along the window, X from 0 to 1 through it, Y from 0, Time Dilation's Min, to 1, its Max. Without keys, the Min all the way. */
	UPROPERTY(EditAnywhere, Category = "Slow Motion Window")
	FRuntimeFloatCurve SlowMotionCurve;

	/**
	 * The game's speed where the curve is 0, Min, and where it is 1, Max; the curve stays within them. Never below 0.1: the window runs on its
	 * animation's time, which slows down with the game.
	 */
	UPROPERTY(EditAnywhere, Category = "Slow Motion Window")
	FFloatInterval TimeDilation = FFloatInterval(0.3f, 1.0f);

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/** While it lasts, the mesh's owner ignores these inputs, such as Input.Move so an attack neither steers nor turns. Facing a target and warping still move it. */
UCLASS(meta = (DisplayName = "Input Block Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_InputBlockWindow : public UKzAnimationNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_InputBlockWindow();

	UPROPERTY(EditAnywhere, Category = "Input Block Window", meta = (Categories = "Input"))
	FGameplayTagContainer Inputs;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

private:
	/** Unique per window, so one ending does not lift another's block, as the next attack blends in. */
	FName GetSourceID() const;
};