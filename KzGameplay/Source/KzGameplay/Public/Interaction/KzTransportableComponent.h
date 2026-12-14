// Copyright 2026 kirzo

#pragma once

#include "KzLibMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/KzInteractableInterface.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzTransportableComponent.generated.h"

class UPrimitiveComponent;
class UKzInputModifier_Capture;
struct FCollisionQueryParams;
struct FKzGroupSweepShape;
class UKzInteractableComponent;
class UKzInteractorComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzOnHoldersChangedSignature, int32, Holders, int32, Required);

/** How the holders of a transportable move it. */
UENUM(BlueprintType)
enum class EKzTransportMode : uint8
{
	/** Lifted: it stops simulating while held, and its holders carry its weight. */
	Carry,

	/** Dragged along the floor: it goes on simulating, pushed and pulled as hard as its holders are strong, and the floor bears its weight. */
	Drag
};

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

	/** What the holder grabbed the object by, which they face: the object's centre may not line up with it. */
	UPROPERTY()
	TObjectPtr<UKzInteractableComponent> Interactable;

	/** Where the holder stands, relative to the object and turned with its heading. */
	FVector LocalSpot = FVector::ZeroVector;

	/** How far above the holder the object was when they grabbed it. */
	double HeightOffset = 0.0;
};

/**
 * Lets one or more characters move the owner together, lifting it (Carry) or dragging it along the floor (Drag). Their input is captured as
 * intent: the object moves as one body with its holders, optionally turning to fit everyone's push, and leads each holder back to the spot
 * they grabbed it from, turned to face what they grabbed. Holders have State.Transporting while they hold it, which keeps them from jumping
 * and, on an AKzCharacter, from turning to where they are steered; another character needs its own movement to stop turning it.
 *
 * Expects the owner's root to be the moved primitive, with Query and Physics collision. It simulates physics whenever nobody carries it, with
 * its centre of mass lowered so that it rights itself instead of staying on its side. Carried, its holders bear its weight through
 * SetHolderLoad; dragged, they pull with GetHolderStrength. Both are virtual, for a game to plug in its own weight and strength.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent))
class KZGAMEPLAY_API UKzTransportableComponent : public UActorComponent, public IKzInteractableInterface
{
	GENERATED_BODY()

public:
	UKzTransportableComponent();

	/** Whether the holders lift the object or drag it along the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transportable")
	EKzTransportMode Mode = EKzTransportMode::Carry;

	/** Height of the centre of mass above the bottom of the object, as a fraction of its height. The lower, the harder it is to tip over. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transportable", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float CenterOfMassHeight = 0.1f;

	/** Local axes the object may move along. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (Bitmask, BitmaskEnum = "/Script/KzLib.EKzAxis2D"))
	int32 AllowedAxes = (int32)(EKzAxis2D::X | EKzAxis2D::Y);

	/** Lets the holders turn the object: opposed pushes spin it and an idle holder becomes the pivot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement")
	bool bRotates = false;

	/** Fastest the object turns (degrees per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (ClampMin = 0.0, EditCondition = "bRotates"))
	float MaxTurnRate = 90.0f;

	/** Multiplier on the move while any holder gives no input, so the rest do not drag them along. A turning object pivots on a lone idle holder on top of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Movement", meta = (ClampMin = 0.0, ClampMax = 1.0))
	float IdleHolderScale = 0.0f;

	/** How far a carried object leaves the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 0.0, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	float LiftHeight = 0.0f;

	/** Angle the object tilts towards its holders while they are fewer than MinHolders, lifting their end with the far one on the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 0.0, ClampMax = 90.0, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	float TiltAngle = 0.0f;

	/** How fast the object eases into its lifted or tilted pose and follows its holders up and down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 0.0, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	float PoseInterpSpeed = 10.0f;

	/** Holders needed before the object moves at all. Below it, it waits on the floor or tilted by TiltAngle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 1, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	int32 MinHolders = 1;

	/** Fraction of the slowest holder's max speed the object moves at with a single holder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 0.0, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	float SpeedScale = 0.5f;

	/** Fraction of the slowest holder's max speed the object moves at with FullSpeedHolders or more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 0.0, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	float FullSpeedScale = 1.0f;

	/** Holders needed to reach FullSpeedScale; the speed grows evenly with each one up to there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable|Carry", meta = (ClampMin = 1, EditCondition = "Mode == EKzTransportMode::Carry", EditConditionHides))
	int32 FullSpeedHolders = 4;

	/** How far a holder may end up from their spot before they let go: held back by geometry, or above or below a dragged object that fell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable", meta = (ClampMin = 0.0))
	float BreakDistance = 60.0f;

	/** How fast holders turn to face what they grabbed (degrees per second). 0 turns them at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transportable", meta = (ClampMin = 0.0))
	float HolderTurnRate = 720.0f;

	/** Runs for every new holder. */
	UPROPERTY(EditAnywhere, Category = "Transportable")
	FScriptableAction HoldAction;

	/** Broadcasts whenever a holder joins or leaves, with how many are needed to move, for the UI. */
	UPROPERTY(BlueprintAssignable)
	FKzOnHoldersChangedSignature OnHoldersChanged;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** True when enough holders hold the object for it to move. */
	UFUNCTION(BlueprintPure, Category = "Transportable")
	bool CanMove() const;

	/** Kilograms of the object each holder bears: carried, its mass shared between them, the floor standing in for the hands it lacks below MinHolders. Zero when dragged. */
	UFUNCTION(BlueprintPure, Category = "Transportable")
	float GetHolderLoad() const;

protected:
	virtual void BeginPlay() override;

	/** Kilograms a holder drags with, and shoves aside what a carried object runs into. By default what its movement accelerates its own mass with. */
	virtual float GetHolderStrength(const AActor& Holder) const;

	/** Gives a holder the kilograms of the object it bears, every frame it carries it and zero once it lets go. Does nothing by default. */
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

		/** Max speed of the slowest holder, zero if none of them moves. */
		double MaxSpeed = 0.0;
	};

	UPROPERTY(Transient)
	TObjectPtr<UPrimitiveComponent> MovedPrimitive;

	UPROPERTY(Transient)
	TArray<FKzTransportHolder> Holders;

	/** Mass of the object as it was picked up, while it still simulated. */
	float Mass = 0.0f;

	/** Heading of a carried object, kept apart from the tilt so turning never mixes the two. */
	double Yaw = 0.0;

	/** Tilt of a carried object on top of its heading. */
	FQuat Tilt = FQuat::Identity;

	/** Height a carried object rests at with no lift. */
	double BaseZ = 0.0;

	/** Mass of the bodies a carried object pushed last frame, which slows the next. */
	float PushedMass = 0.0f;

	/** Impulse a dragged object got last frame, its velocity then and that frame's time, to measure what held it back. */
	FVector LastImpulse = FVector::ZeroVector;
	FVector LastVelocity = FVector::ZeroVector;
	float LastDeltaTime = 0.0f;

	/** Force holding a dragged object back, friction mostly, smoothed over the last frames. */
	double Resistance = 0.0;

	void TickCarried(float DeltaTime);
	void TickDragged(float DeltaTime);

	FHolderFit FitHolders() const;

	/** Strength of every holder together, in kilograms. */
	float GetTotalStrength() const;

	/** Adds each holder's shape for a group sweep, and has Params ignore them. */
	void GetHolderShapes(TArray<FKzGroupSweepShape, TInlineAllocator<5>>& OutShapes, FCollisionQueryParams& Params) const;

	/** Moves each holder with their spot, at SpotVelocities, and back onto it, turning them to face what they grabbed. */
	void SteerHolders(TConstArrayView<FVector> SpotVelocities, float DeltaTime) const;

	/** Drops a holder, and any destroyed one with it; the last one out lets a carried object go back to simulating. */
	void RemoveHolder(AActor* Avatar);

	FQuat GetYawQuat() const { return FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)); }
	FVector GetSpot(const FKzTransportHolder& Holder) const;
};