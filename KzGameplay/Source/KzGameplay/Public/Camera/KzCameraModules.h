// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/KzCameraModule.h"
#include "Components/KzComponentReference.h"
#include "Core/KzTypes.h"
#include "Misc/KzTransformSource.h"
#include "KzCameraModules.generated.h"

UENUM(BlueprintType)
enum class EKzCameraDeadZoneUnits : uint8
{
	Centimeters,

	/** Fractions of half the screen, at the focus's depth. */
	Screen
};

UENUM(BlueprintType)
enum class EKzCameraDeadZoneAlignment : uint8
{
	/** The box turns with the view: its depth runs along it. */
	View,

	/**
	 * The box lies level, for a target that walks the ground under a camera looking down on it. Space and Yaw turn it about the vertical;
	 * Vertical runs along its forward on the ground, and Height up and down in the world.
	 */
	Level
};

UENUM(BlueprintType)
enum class EKzCameraDeadZoneShape : uint8
{
	Box,

	/** An ellipse, or an ellipsoid with depth or height, whose radii are the half sizes: equal ones make a circle or a sphere. */
	Round
};

UENUM(BlueprintType)
enum class EKzCameraLeadSource : uint8
{
	/** Where the pawn's player wants to go, at its top speed. Moves without input (attacks, knockbacks) don't count. */
	MovementInput,

	/** The target's velocity, whatever moves it. */
	Velocity
};

UENUM(BlueprintType)
enum class EKzCameraLookAt : uint8
{
	/** A fixed direction, given in the Look At's Space. */
	Direction,

	/** The rig's target. */
	Target,

	/** The focus: the target as the focus stages leave it, smoothed and led. */
	Focus,

	/** A component, socket or world point. */
	Point
};

UENUM(BlueprintType)
enum class EKzCameraPushToward : uint8
{
	/** The focus: the target as the focus stages leave it, smoothed and led. */
	Focus,

	/** The rig's target where it is this frame, which may be off the middle of the screen. */
	Target
};

UENUM(BlueprintType)
enum class EKzCameraRotationBase : uint8
{
	/** Where the camera points hanging from its anchor, before aiming. */
	Rest,

	/** A fixed world direction. */
	World
};

UENUM(BlueprintType)
enum class EKzCameraFocus : uint8
{
	Distance,

	/** The rig's target. */
	Target
};

/**
 * Lets the target move inside a zone around the focus without moving it; leaving the zone drags the focus along. The zone is a box or round,
 * with axes that follow the view or lie level under it. Its half sizes are a round zone's radii.
 */
UCLASS(meta = (DisplayName = "Dead Zone"))
class KZGAMEPLAY_API UKzCameraModule_DeadZone : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_DeadZone();

	/** In Screen, along the view the camera keeps its distance, and a level box's height stays in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone")
	EKzCameraDeadZoneUnits Units = EKzCameraDeadZoneUnits::Centimeters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone")
	EKzCameraDeadZoneAlignment Alignment = EKzCameraDeadZoneAlignment::View;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone")
	EKzCameraDeadZoneShape Shape = EKzCameraDeadZoneShape::Box;

	/** What a level box turns from: the view (Camera), the point the camera hangs from (Reference), the spline there (Spline) or the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (EditCondition = "Alignment == EKzCameraDeadZoneAlignment::Level", EditConditionHides))
	EKzCameraSpace Space = EKzCameraSpace::Camera;

	/**
	 * Turns a level box about the vertical from its space's forward, e.g. to line it up with the level instead of the screen.
	 * In Screen units each side reaches as far as the target goes along it before it leaves Horizontal and Vertical of the screen.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (Units = "Degrees", EditCondition = "Alignment == EKzCameraDeadZoneAlignment::Level", EditConditionHides))
	float Yaw = 0.0f;

	/** Half width, across the screen. 0 means no dead zone on that axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (ClampMin = "0"))
	float Horizontal = 100.0f;

	/** Half height, up and down the screen. Level, it runs along the ground: in Screen units, as much ground as takes up that much screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (ClampMin = "0"))
	float Vertical = 50.0f;

	/** Half depth, towards and away from the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (ClampMin = "0", Units = "Centimeters", EditCondition = "Units == EKzCameraDeadZoneUnits::Centimeters && Alignment == EKzCameraDeadZoneAlignment::View", EditConditionHides))
	float Depth = 0.0f;

	/** Half height of a level box, up and down in the world, so a jump stays inside it. Always in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (ClampMin = "0", Units = "Centimeters", EditCondition = "Alignment == EKzCameraDeadZoneAlignment::Level", EditConditionHides))
	float Height = 0.0f;

	/** Time the box takes to come to a full stop once the target stops pushing it, braking evenly from the speed it was pushed at. 0 stops it dead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dead Zone", meta = (ClampMin = "0", Units = "Seconds"))
	float Inertia = 0.0f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
	virtual void InheritState_Implementation(const UKzCameraModule* From) override;

private:
	FVector Center = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;

	/** Deceleration that stops the box in Inertia seconds from the speed it was last pushed at. */
	double Braking = 0.0;

	FVector HalfSize = FVector::ZeroVector;
	bool bInitialized = false;

	/** Half sizes in centimetres along the box's X, Y and Z: depth or ground, horizontal, and vertical or height. */
	FVector GetHalfSize(const FKzCameraContext& Context, const FQuat& Axes) const;

	FQuat GetAxes(const FKzCameraContext& Context) const;
};

/** Moves the focus ahead of the target as it moves, to show more of where it is going. With a dead zone, only while the target pushes it. */
UCLASS(meta = (DisplayName = "Look Ahead"))
class KZGAMEPLAY_API UKzCameraModule_LookAhead : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_LookAhead();

	/** Velocity is used when the target isn't a pawn. With several targets, their average. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead")
	EKzCameraLeadSource Source = EKzCameraLeadSource::MovementInput;

	/** Any push past Dead Angle counts as a full one: the lead is Max Lead the way the input points without its Ignored Axes, whether the stick is pushed halfway, on a diagonal or the pawn sprints. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (EditCondition = "Source == EKzCameraLeadSource::MovementInput", EditConditionHides))
	bool bDigitalInput = false;

	/** The frame of Ignored Axes: the view as last seen (Camera), the point the camera hangs from (Reference), the spline there (Spline) or the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead")
	EKzCameraSpace Space = EKzCameraSpace::Camera;

	/** Axes of Space the source doesn't lead along. In Camera, X is the depth, Y across the screen and Z up it: with Z ignored, walking into a tilted view or jumping holds the lead. A camera from above leads up the screen without Z. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (Bitmask, BitmaskEnum = "/Script/KzLib.EKzAxis3D"))
	int32 IgnoredAxes = static_cast<int32>(EKzAxis3D::X) | static_cast<int32>(EKzAxis3D::Z);

	/** A push this close to the Ignored Axes counts as none and the lead stays, such as a stick held up with a little to the side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (EditCondition = "IgnoredAxes != 0", EditConditionHides, ClampMin = "0", ClampMax = "89", Units = "Degrees"))
	float DeadAngle = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead")
	EKzCameraDeadZoneUnits Units = EKzCameraDeadZoneUnits::Centimeters;

	/** How far ahead, in time, at the source's speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (ClampMin = "0", Units = "Seconds", EditCondition = "Source != EKzCameraLeadSource::MovementInput || !bDigitalInput", EditConditionHides))
	float LeadTime = 0.5f;

	/** In Screen units, a share of half the screen's width, so the target keeps its place on screen at any distance. 0 turns the lead off, e.g. in a layer that overrides it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (ClampMin = "0"))
	float MaxLead = 200.0f;

	/** How long the lead takes to settle when the target turns or stops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (ClampMin = "0", Units = "Seconds"))
	float SmoothingTime = 0.5f;

	/**
	 * Keeps the lead while the source is still, instead of easing back to the target: letting go of the input keeps showing where it was heading.
	 * With Velocity, what is kept is what is left once the target has braked.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead")
	bool bHoldWhenIdle = true;

	/** Time standing still before the lead starts easing back, when it isn't held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look Ahead", meta = (ClampMin = "0", Units = "Seconds", EditCondition = "!bHoldWhenIdle", EditConditionHides))
	float ReturnDelay = 0.5f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
	virtual void InheritState_Implementation(const UKzCameraModule* From) override;

private:
	float IdleTime = 0.0f;
	FVector DesiredLead = FVector::ZeroVector;

	/** The longest desired lead of the last moments, which standing still keeps. */
	FVector PeakLead = FVector::ZeroVector;
	float PeakAge = 0.0f;

	FVector Lead = FVector::ZeroVector;
	FVector Rate = FVector::ZeroVector;
	bool bInitialized = false;

	/** The source is where the input points, not how fast: a direction instead of a velocity. */
	bool IsDigital() const { return bDigitalInput && Source == EKzCameraLeadSource::MovementInput; }

	/** DesiredLead moved on for the source's velocity, along each axis of the dead zone's box. */
	FVector GetDesiredLead(const FKzCameraContext& Context, const FKzCameraPose& Pose, const FVector& Velocity) const;
};

/**
 * Keeps the focus out of the blocking camera limits and inside the confining ones the target is in, before it is smoothed.
 * The focus slides along blocking shapes from where it was, so a target that walks deep into one never pulls it through to the other side.
 */
UCLASS(meta = (DisplayName = "Limits"))
class KZGAMEPLAY_API UKzCameraModule_Limits : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Limits();

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
	virtual void InheritState_Implementation(const UKzCameraModule* From) override;

private:
	/** The focus as the limits left it last frame, outside every blocking shape. */
	FVector Position = FVector::ZeroVector;

	bool bInitialized = false;
};

/** Makes the focus trail the target, with optional caps so sudden moves don't drag the camera along at their speed. */
UCLASS(meta = (DisplayName = "Lag"))
class KZGAMEPLAY_API UKzCameraModule_Lag : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Lag();

	/** How far behind, in time, the focus trails a target moving at constant speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lag", meta = (ClampMin = "0", Units = "Seconds"))
	float LagTime = 0.3f;

	/** Top speed of the focus. Keep it above the target's normal top speed, so it only bites on sudden moves. 0 means no cap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lag", meta = (ClampMin = "0", ForceUnits = "CentimetersPerSecond"))
	float MaxSpeed = 0.0f;

	/** Top acceleration of the focus, which also brakes it in time to stop on the target. 0 means no cap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lag", meta = (ClampMin = "0", ForceUnits = "CentimetersPerSecondSquared"))
	float MaxAcceleration = 0.0f;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
	virtual void InheritState_Implementation(const UKzCameraModule* From) override;

private:
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	bool bInitialized = false;
};

/** Hangs the camera ahead of or behind its point on the follower's spline. Does nothing without a spline. */
UCLASS(meta = (DisplayName = "Spline Offset"))
class KZGAMEPLAY_API UKzCameraModule_SplineOffset : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_SplineOffset();

	/** Positive is ahead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spline Offset", meta = (Units = "Centimeters"))
	float Offset = 0.0f;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/** Hangs the camera from the focus instead of its anchor, for cameras without a spline. Locked world axes keep the anchor's value. */
UCLASS(meta = (DisplayName = "Follow"))
class KZGAMEPLAY_API UKzCameraModule_Follow : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Follow();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Follow")
	bool bLockX = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Follow")
	bool bLockY = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Follow")
	bool bLockZ = false;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/** Moves the camera after the Arm: an offset along the view adds to its length. */
UCLASS(meta = (DisplayName = "Position Offset"))
class KZGAMEPLAY_API UKzCameraModule_PositionOffset : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_PositionOffset();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Position Offset")
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Position Offset")
	EKzCameraSpace Space = EKzCameraSpace::Reference;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/**
 * Moves the camera along its line to the focus or the target by a share of the distance, so that point keeps its place on screen and grows,
 * and can turn it toward the point. It works on the aimed camera, so a Look At doesn't undo the turn.
 * A share suits any camera, near or far, and being its own kind it replaces none of theirs: an impulse can push in on a hit.
 */
UCLASS(meta = (DisplayName = "Push"))
class KZGAMEPLAY_API UKzCameraModule_Push : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Push();

	/** The point it moves toward and turns to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Push")
	EKzCameraPushToward Toward = EKzCameraPushToward::Focus;

	/** How much of the distance to the point the camera moves in; negative pulls it back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Push", meta = (ClampMax = "90", UIMin = "-100", Units = "Percent"))
	float Amount = 25.0f;

	/** How much it turns to face the point: 0 doesn't turn it, 100 puts the point in the middle of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Push", meta = (ClampMin = "0", ClampMax = "100", Units = "Percent"))
	float Turn = 0.0f;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/**
 * Moves the camera, in a plane, towards the focus it hangs away from: off the spline with a follower, or off a fixed anchor.
 * Pointless with Follow, which already hangs the camera from the focus.
 */
UCLASS(meta = (DisplayName = "Pan"))
class KZGAMEPLAY_API UKzCameraModule_Pan : public UKzCameraModule
{
	GENERATED_BODY()

public:
	/** Normal of the plane the camera pans in, in the reference frame. Zero pans in the view plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pan")
	FVector PlaneNormal = FVector::ZeroVector;

	/** Farthest the camera pans; it slows down as it gets close. 0 means no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pan", meta = (ClampMin = "0", Units = "Centimeters"))
	float MaxDistance = 300.0f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;

private:
	FVector GetPlaneNormal(const FKzCameraContext& Context, const FKzCameraPose& Pose) const;
};

/**
 * Keeps the camera at a fixed distance from the focus, like a spring arm without lag, moving it only along one direction: by default its resting view.
 * Where it is along the spline and how high still come from the anchor, so limits and markers keep working.
 */
UCLASS(meta = (DisplayName = "Arm"))
class KZGAMEPLAY_API UKzCameraModule_Arm : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Arm();

	/** Distance from the camera to the focus, measured along the arm's direction, so the target keeps its size on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arm", meta = (ClampMin = "0", ForceUnits = "Centimeters"))
	float Length = 800.0f;

	/**
	 * The arm moves along the camera's view: Reference, the resting view hanging from its anchor; Camera, where the aim points it from where it hangs;
	 * World, the camera's own rotation taken in world axes; Spline, the resting view as if it hung turned with the spline.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arm")
	EKzCameraSpace Space = EKzCameraSpace::Reference;

	/** World axes the arm may move the camera along; the others are taken out of its direction. Without Z the arm stays level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arm", meta = (Bitmask, BitmaskEnum = "/Script/KzLib.EKzAxis3D"))
	int32 Axes = static_cast<int32>(EKzAxis3D::X | EKzAxis3D::Y | EKzAxis3D::Z);

	/**
	 * Farthest the arm moves the camera from where it hangs (the spline, with a follower), forwards or back.
	 * Within it the camera keeps Length from the focus; past it, the target gets closer or farther. 0 means no limit.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arm", meta = (ClampMin = "0", ForceUnits = "Centimeters"))
	float MaxDistance = 0.0f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/**
 * Moves the camera back along a direction, as an Arm would, just enough for every target to fit the screen less a margin, up to Max Length.
 * It runs once the offsets have moved the camera and fits each side of the screen on its own, so a Position Offset that shifts the framing
 * keeps it. The screen is the first local player's as the engine projects it: field of view, aspect ratio and black bars.
 */
UCLASS(meta = (DisplayName = "Frame Group"))
class KZGAMEPLAY_API UKzCameraModule_FrameGroup : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_FrameGroup();

	/** Margin kept clear at each edge, as a fraction of the screen: X at the left and the right, Y at the top and the bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frame Group", meta = (ClampMin = "0", ClampMax = "0.45"))
	FVector2D ScreenEdgePadding = FVector2D(0.1, 0.1);

	/** Farthest from the focus it takes the camera, measured as the Arm measures its Length. Past it, whoever is left behind leaves the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frame Group", meta = (ClampMin = "0", ForceUnits = "Centimeters"))
	float MaxLength = 6000.0f;

	/** As the Arm's: the view the camera moves back along. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frame Group")
	EKzCameraSpace Space = EKzCameraSpace::Reference;

	/** As the Arm's: world axes the camera may move along. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frame Group", meta = (Bitmask, BitmaskEnum = "/Script/KzLib.EKzAxis3D"))
	int32 Axes = static_cast<int32>(EKzAxis3D::X | EKzAxis3D::Y | EKzAxis3D::Z);

	/** Time the camera takes to settle at a new distance as the targets spread out or come together. 0 moves it at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frame Group", meta = (ClampMin = "0", Units = "Seconds"))
	float SmoothingTime = 0.5f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
	virtual void InheritState_Implementation(const UKzCameraModule* From) override;

private:
	/** How far back it has the camera from where the stages before left it. */
	double Extra = 0.0;
	double Rate = 0.0;
	bool bInitialized = false;
};

UCLASS(meta = (DisplayName = "Look At"))
class KZGAMEPLAY_API UKzCameraModule_LookAt : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_LookAt();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At")
	EKzCameraLookAt Mode = EKzCameraLookAt::Focus;

	/** Direction to look along, in Space. The default suits a level that runs along X, or along its spline in Spline, seen from its side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (EditCondition = "Mode == EKzCameraLookAt::Direction", EditConditionHides))
	FVector Direction = FVector(0.0f, -1.0f, 0.0f);

	/** The frame Direction is given in: World; Reference, the anchor's; Spline, the follower's spline where the camera hangs, so the camera turns with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (EditCondition = "Mode == EKzCameraLookAt::Direction", EditConditionHides, InvalidEnumValues = "Camera"))
	EKzCameraSpace Space = EKzCameraSpace::World;

	/** Added to the target's or the focus's location, e.g. to aim at the chest instead of the feet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (EditCondition = "Mode == EKzCameraLookAt::Target || Mode == EKzCameraLookAt::Focus", EditConditionHides))
	FVector TargetOffset = FVector::ZeroVector;

	/** A component or socket plus its offset. With nothing picked, the offset is a world location. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look At", meta = (EditCondition = "Mode == EKzCameraLookAt::Point", EditConditionHides))
	FKzComponentSocketReference Point;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;

private:
	/** Point, resolved once. */
	FKzTransformSource PointSource;
};

/** Keeps the camera pointing within an elliptical cone, so aiming can't undo the framing. A perfect cone when both angles match. */
UCLASS(meta = (DisplayName = "Rotation Limit"))
class KZGAMEPLAY_API UKzCameraModule_RotationLimit : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_RotationLimit();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation Limit")
	EKzCameraRotationBase Base = EKzCameraRotationBase::Rest;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation Limit", meta = (EditCondition = "Base == EKzCameraRotationBase::World", EditConditionHides))
	FVector Direction = FVector(0.0f, -1.0f, 0.0f);

	/** Furthest turn left or right from the base. 0 locks it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation Limit", meta = (ClampMin = "0", ClampMax = "180", Units = "Degrees"))
	float MaxYaw = 15.0f;

	/** Furthest turn up or down from the base. 0 locks it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation Limit", meta = (ClampMin = "0", ClampMax = "89", Units = "Degrees"))
	float MaxPitch = 10.0f;

	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const override;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;

private:
	FQuat GetBase(const FKzCameraContext& Context) const;
};

/** Turns the camera from where it is aimed, in its own frame. */
UCLASS(meta = (DisplayName = "Rotation Offset"))
class KZGAMEPLAY_API UKzCameraModule_RotationOffset : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_RotationOffset();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation Offset")
	FRotator Offset = FRotator::ZeroRotator;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/**
 * Shakes the camera with noise, in real time: in an impulse it shakes through a freeze or a slow motion, which hold the engine's camera shakes.
 * It never fades by itself: the impulse's curve or its layer's weight does, and on its own it keeps shaking, like a handheld camera.
 */
UCLASS(meta = (DisplayName = "Shake"))
class KZGAMEPLAY_API UKzCameraModule_Shake : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_Shake();

	/** How far it moves at most, in the view's axes: X where it looks, Y to its right, Z up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake", meta = (Units = "Centimeters"))
	FVector LocationAmplitude = FVector(0.0f, 5.0f, 5.0f);

	/** How far it turns at most. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake")
	FRotator RotationAmplitude = FRotator(0.5f, 0.5f, 1.0f);

	/** Gives each axis its own frequency, so they don't share a beat, such as on a handheld camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake")
	bool bFrequencyPerAxis = false;

	/** Low sways, high trembles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake", meta = (ClampMin = "0", Units = "Hertz", EditCondition = "!bFrequencyPerAxis", EditConditionHides))
	float Frequency = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake", meta = (ClampMin = "0", ShowUnits, Units = "Hertz", EditCondition = "bFrequencyPerAxis", EditConditionHides))
	FVector LocationFrequency = FVector(20.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake", meta = (ClampMin = "0", ShowUnits, Units = "Hertz", EditCondition = "bFrequencyPerAxis", EditConditionHides))
	FRotator RotationFrequency = FRotator(20.0f);

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;

private:
	float Time = 0.0f;
};

UCLASS(meta = (DisplayName = "Field Of View"))
class KZGAMEPLAY_API UKzCameraModule_FieldOfView : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_FieldOfView();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field Of View", meta = (UIMin = "5", UIMax = "170", Units = "Degrees"))
	float FieldOfView = 90.0f;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};

/** Focus for a cine camera. Blending it in and out opens and closes the aperture. */
UCLASS(meta = (DisplayName = "Depth Of Field"))
class KZGAMEPLAY_API UKzCameraModule_DepthOfField : public UKzCameraModule
{
	GENERATED_BODY()

public:
	UKzCameraModule_DepthOfField();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Depth Of Field")
	EKzCameraFocus Focus = EKzCameraFocus::Target;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Depth Of Field", meta = (ClampMin = "1", Units = "Centimeters", EditCondition = "Focus == EKzCameraFocus::Distance", EditConditionHides))
	float FocusDistance = 1000.0f;

	/** F-stop. Lower blurs more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Depth Of Field", meta = (ClampMin = "1"))
	float Aperture = 2.8f;

protected:
	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) override;
};