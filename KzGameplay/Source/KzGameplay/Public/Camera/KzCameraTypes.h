// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"
#include "Curves/CurveFloat.h"
#include "KzCameraTypes.generated.h"

class AActor;
class UKzCameraModule;
class UKzCameraProfile;
class UKzCameraRigComponent;
class UKzSplineFollowerComponent;

/** When a camera module runs. Modules run by stage, so their order doesn't depend on which layer brings them. */
UENUM(BlueprintType)
enum class EKzCameraStage : uint8
{
	/** Filters which moves of the target the focus follows. */
	Track,

	/** Moves the focus ahead of the target. */
	Lead,

	/** Keeps the focus off the camera limits, before it is smoothed. */
	Limit,

	/** Smooths the focus. */
	Smooth,

	/** Where the camera hangs from, once a driven spline follower has taken the focus onto its spline. */
	Anchor,

	Position,

	/** Sets how far the camera stays from the focus. */
	Distance,

	/** Moves the camera by set amounts on top of where the stages before left it, so they add to a Distance instead of being undone by it. */
	Offset,

	/** Moves the camera back until what it frames fits the screen, once the offsets have shifted the framing. */
	Frame,

	/** Points the camera, replacing its rotation. */
	Aim,

	/** Limits where the camera can point. */
	Constraint,

	/** Turns the camera from where it is aimed. */
	Rotation,

	/** Moves and turns the camera toward a point once it is placed and aimed, so no Aim undoes it; the view the stages before see stays still. */
	Push,

	/** Shakes the camera once it is placed and aimed; the view the stages before see stays still. */
	Shake,

	Lens
};

UENUM(BlueprintType)
enum class EKzCameraSpace : uint8
{
	/** The frame of the point the camera hangs from. */
	Reference,

	/** The view: X where it looks, Y its right. Once the camera hangs, as aimed from there this frame; before, as last seen. */
	Camera,

	World,

	/** The follower's spline where the camera hangs from it: X toward the spline's end, Y its right. Without a spline, Reference. */
	Spline
};

/** What the camera looks like this frame. Modules take it and return it changed. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzCameraPose
{
	GENERATED_BODY()

	/** The point the camera follows: the target, as the focus stages leave it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FVector Focus = FVector::ZeroVector;

	/** How far the target may stray from the focus without moving it, along the axes of FocusSlackRotation. Set by a dead zone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (Units = "Centimeters"))
	FVector FocusSlack = FVector::ZeroVector;

	/** The dead zone's axes: the view's, or level under it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FRotator FocusSlackRotation = FRotator::ZeroRotator;

	/** The dead zone is round, with FocusSlack as its radii, rather than a box. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	bool bFocusSlackRound = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (Units = "Degrees"))
	float FieldOfView = 90.0f;

	/** 0 leaves the camera's focus alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (Units = "Centimeters"))
	float FocusDistance = 0.0f;

	/** F-stop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float Aperture = 22.0f;

	/** A side without focus takes the other's distance with a closed aperture, so the blur fades in and out. */
	static FKzCameraPose Blend(const FKzCameraPose& A, const FKzCameraPose& B, float Alpha);
};

/** What a camera module knows besides the pose. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzCameraContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UKzCameraRigComponent> Rig = nullptr;

	/** The spline follower on the camera's actor, if any. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UKzSplineFollowerComponent> Follower = nullptr;

	/** What the camera follows: the first of Targets. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	TObjectPtr<AActor> Target = nullptr;

	/** Everything the camera frames, Target first. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	TArray<TObjectPtr<AActor>> Targets;

	/** The middle of the targets this frame, the centre of the box around them in the view's axes; without a target, the anchor's location. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FVector TargetLocation = FVector::ZeroVector;

	/** Where the camera hangs from before the anchor modules: the follower's spline point, or the rig's parent. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FTransform Anchor;

	/** Frame of the point the camera hangs from, after the anchor modules. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FTransform Reference;

	/** The camera's offset from the point it hangs from, as authored. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FTransform CameraRelative;

	/** Where the camera points hanging from its anchor, before any Aim module. During the focus stages, last frame's. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FRotator Rest = FRotator::ZeroRotator;

	/** Where the camera points once aimed from where it hangs, before anything moves it. Unset during the focus stages. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FRotator View = FRotator::ZeroRotator;

	/** Last frame's view, for modules that work in screen terms. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FMinimalViewInfo LastView;

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float DeltaTime = 0.0f;

	/** The camera jumped this frame (start, respawn); smoothing modules snap. */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	bool bTeleport = false;
};

/** A layer of camera modules brought by a volume, a marker or Blueprint. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzCameraLayerSettings
{
	GENERATED_BODY()

	/** A preset under Modules: a module there replaces the profile's of its kind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	TObjectPtr<UKzCameraProfile> Profile;

	/** Each module replaces the one of its kind from the layers below, and from Profile. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "Camera")
	TArray<TObjectPtr<UKzCameraModule>> Modules;

	/** Higher wins. Among equals, the latest activated wins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (InlineEditConditionToggle))
	bool bOverrideBlendTime = false;

	/** Time to blend in and out. Without it, the rig's default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bOverrideBlendTime", ClampMin = "0", Units = "Seconds"))
	float BlendTime = 1.0f;

	/**
	 * While active, hides every layer activated before it, whatever their priority: the camera starts again from the rig's modules plus this layer's.
	 * With no modules it returns the camera to its defaults. When it goes away, the hidden layers come back.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	bool bClearPrevious = false;
};

/** A camera module that comes and goes by itself, on top of every layer, such as a push in on a hit. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzCameraImpulse
{
	GENERATED_BODY()

	/**
	 * Works from what the module of its kind in the layers below leaves, so a shake or an offset adds to theirs.
	 * A kind that sets a value, such as Look At or Field Of View, takes over while it lasts, and a Rotation Limit can only narrow theirs.
	 * Only kinds that adjust a camera already placed, from the Offset stage on.
	 */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category = "Camera", meta = (GetAllowedClasses = "/Script/KzGameplay.KzCameraModule:GetImpulseClasses"))
	TObjectPtr<UKzCameraModule> Module;

	/** In real seconds: a slowed or frozen world doesn't hold it. Zero plays nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "0", Units = "Seconds"))
	float Duration = 0.5f;

	/** How much of the module is in: X from 0 to 1 through Duration, Y from 0, none, to 1, all of it. Without keys, it rises and falls in an arc. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FRuntimeFloatCurve Curve;

	bool IsSet() const { return Module && Duration > 0.0f; }

	/** The module's alpha at Time, from 0 to 1 through Duration. */
	float GetAlpha(float Time) const;
};