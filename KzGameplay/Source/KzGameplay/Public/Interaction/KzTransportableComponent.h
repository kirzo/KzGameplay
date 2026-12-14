// Copyright 2026 kirzo

#pragma once

#include "KzLibMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Interaction/KzInteractableInterface.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzTransportableComponent.generated.h"

class UPrimitiveComponent;
class UKzInputModifier_Capture;
struct FCollisionQueryParams;
struct FKzGroupSweepShape;
class UKzInteractableComponent;
class UKzInteractorComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzOnHoldersChangedSignature, int32, Holders, bool, bLifted);

/** Somebody holding a transportable, and where. */
USTRUCT()
struct FKzTransportHolder
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Avatar;

	/** Turns the holder's input into the object's intent instead of moving them. */
	UPROPERTY()
	TObjectPtr<UKzInputModifier_Capture> Capture;

	/** Where the holder stands, relative to the object and turned with its heading. */
	FVector LocalSpot = FVector::ZeroVector;

	/** Where the holder faces, in degrees from the object's heading: the way their spot faces, or what they grabbed it by. */
	double LocalFacing = 0.0;

	/** How far above the holder the object was when they grabbed it, or when it was last lifted or set down. */
	double HeightOffset = 0.0;

	/** Whether they grabbed it at an interaction spot. Without one, a lone holder who lifts it has it come to their hands. */
	bool bHasSpot = false;

	/** From their hold pose: how far in front of them it comes to rest, how high their hands carry it and the bone those ride on when alone. */
	double Reach = 0.0;
	double HandHeight = 0.0;
	FName HandSocket;

	/** How high what they hold it by is above the object's origin, once it is upright. */
	double GripHeight = 0.0;
};

/**
 * Lets one or more characters move the owner together. Their input is captured as intent: the object moves as one body with its holders,
 * optionally turning to fit everyone's push, and leads each holder back to the spot they grabbed it from, turned to face what they grabbed.
 * Holders have State.Transporting while they hold it, which keeps them from jumping and, on an AKzCharacter, from turning to where they are
 * steered; another character needs its own movement to stop turning it. Input.Cancel lets go.
 *
 * Its mass against the holders' strength decides everything. If bCanLift and their strength together reaches its mass, they lift it: it stops
 * simulating, each bears a share of its mass through SetHolderLoad and they go slower the closer it is to all they can lift. Otherwise they drag
 * it: it goes on simulating, pushed as hard as they are strong, slower the more friction holds it back, so the floor bears it and one too heavy
 * does not move. It switches between the two as holders join and leave. A lone holder of a lifted object carries it in front of them.
 *
 * How each holder carries it comes from their hold profile (UKzInteractorComponent::HoldProfile), by HoldStyle: lifted, it rides at the height of
 * their hands, and their Pose runs while they hold it. A lone holder who grabbed it with no interaction spot has it come to their hands when they lift
 * it: it moves and turns until its side nearest to them faces them at their reach, and they stay where they are.
 *
 * Expects the owner's root to be the moved primitive, with Query and Physics collision. It simulates physics whenever nobody lifts it, with its
 * centre of mass lowered so that it rights itself instead of staying on its side. GetHolderStrength and SetHolderLoad are virtual, for a game to
 * plug in its own strength and weight.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzTransportableComponent : public UActorComponent, public IKzInteractableInterface
{
	GENERATED_BODY()

public:
	UKzTransportableComponent();

	/** Whether holders strong enough lift it. Off, it is only ever dragged, as a table. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transportable")
	bool bCanLift = true;

	/** How it is held, for each holder's hold profile to answer with their pose. None: the profile's default pose. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transportable")
	FGameplayTag HoldStyle;

	/** Height of the centre of mass above the bottom of the object, as a fraction of its height. The lower, the harder it is to tip over. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transportable", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float CenterOfMassHeight = 0.1f;

	/** Local axes the object may move along. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (Bitmask, BitmaskEnum = "/Script/KzLib.EKzAxis2D"))
	int32 AllowedAxes = (int32)(EKzAxis2D::X | EKzAxis2D::Y);

	/** Lets the holders turn the object: opposed pushes spin it, an idle holder becomes the pivot, and a lone holder turns a lifted one to where they go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement")
	bool bRotates = false;

	/** Fastest the object turns (degrees per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (ClampMin = 0.0, EditCondition = "bRotates"))
	float MaxTurnRate = 90.0f;

	/** Multiplier on the move while any holder gives no input, so the rest do not drag them along. A turning object pivots on a lone idle holder on top of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float IdleHolderScale = 0.0f;

	/** Share of their speed holders lose at the heaviest they can lift: lifted, they go at 1 - CarrySlowdown * Mass / Strength of their speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Lift", meta = (ClampMin = 0.0, ClampMax = 1.0, EditCondition = "bCanLift"))
	float CarrySlowdown = 0.5f;

	/** How fast a lifted object eases level, up to its holders' hands and, for a lone one, round and over to them, and follows them up and down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Lift", meta = (ClampMin = 0.0, EditCondition = "bCanLift"))
	float PoseInterpSpeed = 10.0f;

	/** How far a holder may end up from their spot before they let go: held back by geometry, or above or below a dragged object that fell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable", meta = (ClampMin = 0.0))
	float BreakDistance = 60.0f;

	/** How fast holders turn to face what they grabbed (degrees per second). 0 turns them at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable", meta = (ClampMin = 0.0))
	float HolderTurnRate = 720.0f;

	/** Runs for every new holder. */
	UPROPERTY(EditAnywhere, Category = "Transportable")
	FScriptableAction HoldAction;

	/** Broadcasts whenever a holder joins or leaves, and whenever the object is lifted or set down, for the UI. */
	UPROPERTY(BlueprintAssignable)
	FKzOnHoldersChangedSignature OnHoldersChanged;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** True while its holders lift it; false while they drag it or nobody holds it. */
	UFUNCTION(BlueprintPure, Category = "Transportable")
	bool IsLifted() const { return bLifted; }

	/** Kilograms of the object Holder bears: lifted, its share of the mass by their strength; zero when dragged or not a holder. */
	UFUNCTION(BlueprintPure, Category = "Transportable")
	float GetHolderLoad(const AActor* Holder) const;

	/** Strength of every holder together, in kilograms: what they lift, and what they drag with. */
	UFUNCTION(BlueprintPure, Category = "Transportable")
	float GetTotalStrength() const;

protected:
	virtual void BeginPlay() override;

	/** Kilograms a holder lifts, drags with, and shoves aside what a lifted object runs into. By default what its movement accelerates its own mass with. */
	virtual float GetHolderStrength(const AActor& Holder) const;

	/** Gives a holder the kilograms of the object it bears, every frame it lifts it and zero once it lets go or sets it down. Does nothing by default. */
	virtual void SetHolderLoad(AActor& Holder, float Load) {}

	// --- IKzInteractableInterface Implementation ---
	virtual EKzInteractionResult GetInteractionResult_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable) override { return EKzInteractionResult::Continuous; }
	virtual void OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, const FKzInteraction& Interaction) override;
	virtual bool ShouldKeepInteractionAlive_Implementation(const FKzInteraction& Interaction, EKzInteractionEndReason& OutReason) override;

private:
	/** Where the holders stand and the rigid move that best fits their pushes, per unit of speed. */
	struct FHolderFit
	{
		TArray<FVector, TInlineAllocator<4>> Spots;
		FVector Centroid = FVector::ZeroVector;
		FVector Pivot = FVector::ZeroVector;

		/** Horizontal velocity at unit speed, at most one long. */
		FVector Direction = FVector::ZeroVector;

		/** Degrees per second the object turns about Pivot at unit speed. */
		double TurnRate = 0.0;

		/** Lone holder of a lifted object: degrees it is left to turn about them to point where they go. */
		double HeadingError = 0.0;

		/** Max speed of the slowest holder, zero if none of them moves. */
		double MaxSpeed = 0.0;
	};

	UPROPERTY(Transient)
	TObjectPtr<UPrimitiveComponent> MovedPrimitive;

	UPROPERTY(Transient)
	TArray<FKzTransportHolder> Holders;

	/** Whether its holders lift it right now. */
	bool bLifted = false;

	/** Mass of the object, read while it simulates. */
	float Mass = 0.0f;

	/** Heading of the object, kept apart from the tilt so turning never mixes the two. */
	double Yaw = 0.0;

	/** What a lifted object has left to turn on top of its heading, easing away: its tilt, and its turn to face a lone holder it comes to. */
	FQuat Tilt = FQuat::Identity;

	/** Height a lifted object would rest at on the floor. */
	double BaseZ = 0.0;

	/** Where a lone holder's LocalSpot ends up as the object comes to their hands, while it still does. */
	TOptional<FVector> HandsSpot;

	/** Mass of the bodies a lifted object pushed last frame, which slows the next. */
	float PushedMass = 0.0f;

	/** Impulse a dragged object got last frame, its velocity then and that frame's time, to measure what held it back. */
	FVector LastImpulse = FVector::ZeroVector;
	FVector LastVelocity = FVector::ZeroVector;
	float LastDeltaTime = 0.0f;

	/** Force holding a dragged object back, friction mostly, smoothed over the last frames. */
	double Resistance = 0.0;

	void TickLifted(float DeltaTime);
	void TickDragged(float DeltaTime);

	/** Lifts or sets down the object as its holders' strength against its mass asks. */
	void UpdateLift();
	void Lift();
	void SetDown();

	/** Measures each holder's height against the object, after it was lifted or set down. */
	void ResetHeightOffsets();

	/** Turns the object to face a lone holder with its nearest side and sets the spot it moves to, at their reach. */
	void ComeToHands(FKzTransportHolder& Holder);

	/** World height of a holder's hands while the object is lifted. */
	double GetHandsZ(const FKzTransportHolder& Holder) const;

	FHolderFit FitHolders() const;

	/** Adds each holder's shape for a group sweep, and has Params ignore them. */
	void GetHolderShapes(TArray<FKzGroupSweepShape, TInlineAllocator<5>>& OutShapes, FCollisionQueryParams& Params) const;

	/** Moves each holder with their spot, at SpotVelocities, and back onto it, turning them to face what they grabbed. */
	void SteerHolders(TConstArrayView<FVector> SpotVelocities, float DeltaTime) const;

	/** Drops a holder, and any destroyed one with it; the last one out lets a lifted object go back to simulating. */
	void RemoveHolder(AActor* Avatar);

	FQuat GetYawQuat() const { return FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)); }
	FVector GetSpot(const FKzTransportHolder& Holder) const;
};