// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/KzCameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Containers/KzPriorityStack.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "KzCameraDirector.generated.h"

class AKzCameraZone;
class APlayerController;

/** Something the cameras did, for the camera debugger's history. */
struct FKzCameraEvent
{
	double Time = 0.0;
	FString Text;
};

/**
 * Chooses the camera the first local player sees, and keeps camera rigs awake only while they are in view or blending in.
 * At play start, and after a respawn or a teleport, it cuts to the camera of the zone the player is in, or else the nearest one.
 * While playing, camera zones, camera markers and Blueprint switch cameras, and whoever holds one, such as a fight, keeps it over them.
 * The player controller must not manage its camera target.
 * In the editor it does the same for a Stand-In, the selected one or else the first: the cameras following it sleep, wake and take
 * volumes as in game, and the chosen one shows in the Stand-In's preview.
 */
UCLASS()
class KZGAMEPLAY_API UKzCameraDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** A player that moves farther than this in one frame is taken as respawned, and gets the camera for where it is now. 0 means never. */
	UPROPERTY(BlueprintReadWrite, Category = "Camera Director")
	float TeleportDistance = 1000.0f;

	static UKzCameraDirector* Get(const UObject* WorldContextObject);

	/**
	 * Shows Camera, blending from the current view. A camera with a camera rig becomes the gameplay camera, or waits under the one held.
	 * Instigator is who asked, for the camera debugger; from Blueprint, the caller.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera Director", meta = (DefaultToSelf = "Instigator", HidePin = "Instigator"))
	void SwitchTo(AActor* Camera, const FViewTargetTransitionParams& Blend, const UObject* Instigator = nullptr);

	/** Back to the gameplay camera, from a cutscene, a fixed shot or a finisher. */
	UFUNCTION(BlueprintCallable, Category = "Camera Director", meta = (DefaultToSelf = "Instigator", HidePin = "Instigator"))
	void ReturnToGameplay(const FViewTargetTransitionParams& Blend, const UObject* Instigator = nullptr);

	/**
	 * Keeps Camera as the gameplay camera for Source, in place of the one it held before, until Source releases it or goes away.
	 * Camera zones with the same Priority or a lower one, markers and SwitchTo only choose the camera waiting under it. Among several held,
	 * the highest priority wins, then the latest.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera Director", meta = (DefaultToSelf = "Source"))
	void HoldCamera(UObject* Source, AActor* Camera, const FViewTargetTransitionParams& Blend, int32 Priority = 0);

	/** Lets go of the camera Source holds: the view blends to the next one held, or else to the one waiting, such as the zone's the player is in. */
	UFUNCTION(BlueprintCallable, Category = "Camera Director", meta = (DefaultToSelf = "Source"))
	void ReleaseCamera(UObject* Source, const FViewTargetTransitionParams& Blend);

	/** Cuts to the camera held, or else the one for where the player is now: its zone's or the nearest, with every volume the player is in. Play start and respawns do it on their own. */
	UFUNCTION(BlueprintCallable, Category = "Camera Director")
	void SelectCamera();

	UFUNCTION(BlueprintPure, Category = "Camera Director")
	AActor* GetGameplayCamera() const { return GameplayCamera.Get(); }

	/** The camera zones, markers and SwitchTo chose: the gameplay camera, unless another is held over it. */
	AActor* GetBaseCamera() const { return BaseCamera.Get(); }

	/** The cameras held, for the camera debugger: the first to win comes first. */
	TArray<FString> DescribeHeldCameras() const;

	/** Plays Impulse on the camera in view, or on the one a blend goes to, if it has a camera rig, until it ends or Source goes away. The same impulse again starts it over. */
	UFUNCTION(BlueprintCallable, Category = "Camera Director", meta = (DefaultToSelf = "Source"))
	void PlayImpulse(UObject* Source, const FKzCameraImpulse& Impulse);

	/** Whether the player sees Camera, or is blending to it. */
	UFUNCTION(BlueprintPure, Category = "Camera Director")
	bool IsShowing(const AActor* Camera) const;

	const AKzCameraZone* GetCurrentZone() const { return CurrentZone.Get(); }

	/** Why the camera in view was chosen, and when. */
	const FKzCameraEvent& GetLastSwitch() const { return LastSwitch; }

	/** The latest events, oldest first. */
	const TArray<FKzCameraEvent>& GetHistory() const { return History; }

	/** Adds an event to the camera debugger's history and to the visual logger, under Subject. */
	static void RecordEvent(const UObject* Subject, const FString& Text);

	/** How the camera debugger names an object: an actor by its label, what belongs to one (a component, a task) by its actor's, an impulse's module by what holds it, such as a cue. */
	static FString Describe(const UObject* Object);

	/** The zone Location is in: the highest priority among overlapping ones, then the smallest. */
	static const AKzCameraZone* FindZone(const UObject* WorldContextObject, const FVector& Location);

	/** The camera that would hang nearest to Location. */
	static AActor* FindNearestCamera(const UObject* WorldContextObject, const FVector& Location);

	/** Whether the local players share one view on screen, with no split screen: then they all look through the first player's camera. */
	static bool IsViewShared(const UWorld* World);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return true; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FHeldCamera
	{
		TWeakObjectPtr<const UObject> Source;
		TWeakObjectPtr<AActor> Camera;
		FViewTargetTransitionParams Blend;
		int32 Priority = 0;

		FString Describe() const;
	};

	Kz::TPriorityStack<FHeldCamera, false, TObjectKey<UObject>, false> HeldCameras;

	TWeakObjectPtr<AActor> BaseCamera;
	TWeakObjectPtr<AActor> GameplayCamera;

	/** The gameplay camera there was before another shot, when it changed during it: a sequence goes back to that one by itself. */
	TWeakObjectPtr<AActor> InterruptedCamera;

	/** The player jumped during another shot: the gameplay camera takes every volume the player is in when it comes back. */
	bool bJumpedUnseen = false;

	TWeakObjectPtr<const AKzCameraZone> CurrentZone;

	TWeakObjectPtr<const AActor> LastPlayer;
	FVector LastPlayerLocation = FVector::ZeroVector;

	FKzCameraEvent LastSwitch;
	TArray<FKzCameraEvent> History;

	APlayerController* GetPlayerController() const;

	/** Whom the cameras show: the player's pawn in game, a Stand-In in the editor. */
	const AActor* GetPlayer() const;

	/** Switches to Camera and records Reason for the debugger. After a jump (start, respawn) the camera takes every volume the player is in. */
	void Show(AActor* Camera, const FViewTargetTransitionParams& Blend, const FString& Reason, bool bPlayerJumped = false);

	/** Shows Camera as the gameplay camera. */
	void ShowGameplay(AActor* Camera, const FViewTargetTransitionParams& Blend, const FString& Reason, bool bPlayerJumped = false);

	/** The held camera that wins, or null when none is held or the zone the player is in has a higher priority. */
	const FHeldCamera* GetWinningHold() const;

	void SetBaseCamera(AActor* Camera, const FString& Reason);

	/** Makes the base camera that of the zone Location is in, or else the nearest. Returns why. */
	FString SetBaseCameraFor(const FVector& Location);

	/** Goes to the held camera that wins, with its own blend, or else to the base one with Blend. During another shot it waits for the way back. */
	void UpdateGameplayCamera(const FViewTargetTransitionParams& Blend, const FString& Reason);

	/** Whether the player sees the gameplay camera, or is blending to it, rather than a cutscene or a fixed shot. */
	bool IsShowingGameplay() const;

	/** Wakes the rigs in view or blending in, and puts the rest to sleep. */
	void UpdateRigs(const APlayerCameraManager* CameraManager) const;

	/** With one view on screen, gives the other local players PlayerController's view target: their movement reads their own camera. */
	void ShareView(const APlayerController* PlayerController) const;

	/** In the editor, wakes the chosen camera and puts to sleep the others following Player; rigs following anything else are left be. Without a player, wakes them all. */
	void UpdateEditorRigs(const AActor* Player) const;
};