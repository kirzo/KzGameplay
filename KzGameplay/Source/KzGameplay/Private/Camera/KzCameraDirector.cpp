// Copyright 2026 kirzo

#include "Camera/KzCameraDirector.h"
#include "Actors/KzStandIn.h"
#include "Camera/KzCameraModule.h"
#include "Camera/KzCameraRigComponent.h"
#include "Camera/KzCameraZone.h"
#include "Core/KzRegistrySubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "VisualLogger/VisualLogger.h"

DEFINE_LOG_CATEGORY_STATIC(LogKzCamera, Log, All);

namespace
{
	constexpr int32 MaxHistory = 12;
}

UKzCameraDirector* UKzCameraDirector::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UKzCameraDirector>() : nullptr;
}

bool UKzCameraDirector::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::Editor;
}

TStatId UKzCameraDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKzCameraDirector, STATGROUP_Tickables);
}

APlayerController* UKzCameraDirector::GetPlayerController() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

const AActor* UKzCameraDirector::GetPlayer() const
{
	if (GetWorld()->IsGameWorld())
	{
		const APlayerController* PlayerController = GetPlayerController();
		return PlayerController ? PlayerController->GetPawn() : nullptr;
	}

	// The selected stand-in, or else the first.
	const AKzStandIn* Found = nullptr;
#if WITH_EDITOR
	if (UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this))
	{
		Registry->ForEach<AKzStandIn>([&Found](const AKzStandIn* StandIn)
		{
			if (!Found || StandIn->IsSelectedInEditor())
			{
				Found = StandIn;
			}
		});
	}
#endif
	return Found;
}

FString UKzCameraDirector::Describe(const UObject* Object)
{
	if (const UKzCameraModule* Module = Cast<UKzCameraModule>(Object))
	{
		Object = Module->GetOuter();
		if (Object && Object->HasAnyFlags(RF_ClassDefaultObject))
		{
			Object = Object->GetClass();
		}
	}

	const AActor* Actor = Cast<AActor>(Object);
	if (!Actor && Object)
	{
		Actor = Object->GetTypedOuter<AActor>();
	}
	return Actor ? Actor->GetActorNameOrLabel() : GetNameSafe(Object);
}

void UKzCameraDirector::RecordEvent(const UObject* Subject, const FString& Text)
{
	UE_VLOG(Subject, LogKzCamera, Log, TEXT("%s"), *Text);

	UKzCameraDirector* Director = Get(Subject);
	if (!Director) return;

	if (Director->History.Num() >= MaxHistory)
	{
		Director->History.RemoveAt(0);
	}
	Director->History.Add({ Director->GetWorld()->GetTimeSeconds(), Text });
}

void UKzCameraDirector::SwitchTo(AActor* Camera, const FViewTargetTransitionParams& Blend, const UObject* Instigator)
{
	if (!Camera) return;

	const FString Reason = Instigator ? Describe(Instigator) : FString(TEXT("C++"));
	if (!Camera->FindComponentByClass<UKzCameraRigComponent>())
	{
		Show(Camera, Blend, Reason);
		return;
	}

	SetBaseCamera(Camera, Reason);
	if (!GetWinningHold())
	{
		ShowGameplay(Camera, Blend, Reason);
	}
	else if (!IsShowingGameplay())
	{
		// It would have ended the other shot: the camera held is the one to go to.
		ReturnToGameplay(Blend, Instigator);
	}
}

void UKzCameraDirector::ReturnToGameplay(const FViewTargetTransitionParams& Blend, const UObject* Instigator)
{
	ShowGameplay(GameplayCamera.Get(), Blend, FString::Printf(TEXT("back to gameplay, by %s"), Instigator ? *Describe(Instigator) : TEXT("C++")));
}

FString UKzCameraDirector::FHeldCamera::Describe() const
{
	return FString::Printf(TEXT("held by %s, priority %d"), *UKzCameraDirector::Describe(Source.Get()), Priority);
}

const UKzCameraDirector::FHeldCamera* UKzCameraDirector::GetWinningHold() const
{
	if (HeldCameras.IsEmpty()) return nullptr;

	const FHeldCamera& Held = HeldCameras.Top();
	const AKzCameraZone* Zone = CurrentZone.Get();
	return Zone && Zone->Camera && Zone->Priority > Held.Priority ? nullptr : &Held;
}

TArray<FString> UKzCameraDirector::DescribeHeldCameras() const
{
	const FHeldCamera* Winner = GetWinningHold();
	TArray<FString> Result;
	HeldCameras.ForEachSorted([&Result, Winner](const FHeldCamera& Held, const TObjectKey<UObject>&, int32)
	{
		Result.Add(FString::Printf(TEXT("%s, %s%s"), *UKzCameraDirector::Describe(Held.Camera.Get()), *Held.Describe(), &Held == Winner ? TEXT("") : TEXT(", waiting")));
	});
	return Result;
}

void UKzCameraDirector::HoldCamera(UObject* Source, AActor* Camera, const FViewTargetTransitionParams& Blend, int32 Priority)
{
	if (!Source || !Camera) return;

	const FHeldCamera Held{ Source, Camera, Blend, Priority };
	HeldCameras.Push(Held, Source, Priority);

	const FHeldCamera* Winner = GetWinningHold();
	if (!Winner || Winner->Source != Held.Source)
	{
		RecordEvent(this, FString::Printf(TEXT("%s waits (%s)"), *Describe(Camera), *Held.Describe()));
	}
	UpdateGameplayCamera(Blend, Describe(Source));
}

void UKzCameraDirector::ReleaseCamera(UObject* Source, const FViewTargetTransitionParams& Blend)
{
	if (Source && HeldCameras.Remove(Source) > 0)
	{
		UpdateGameplayCamera(Blend, FString::Printf(TEXT("released by %s"), *Describe(Source)));
	}
}

void UKzCameraDirector::SetBaseCamera(AActor* Camera, const FString& Reason)
{
	BaseCamera = Camera;
	if (const FHeldCamera* Held = GetWinningHold())
	{
		RecordEvent(this, FString::Printf(TEXT("%s waits under %s (%s)"), *Describe(Camera), *Describe(Held->Camera.Get()), *Reason));
	}
}

void UKzCameraDirector::UpdateGameplayCamera(const FViewTargetTransitionParams& Blend, const FString& Reason)
{
	const FHeldCamera* Held = GetWinningHold();
	AActor* Camera = Held ? Held->Camera.Get() : BaseCamera.Get();
	if (!Camera || Camera == GameplayCamera.Get()) return;

	const FViewTargetTransitionParams CameraBlend = Held ? Held->Blend : Blend;
	const FString CameraReason = Held ? Held->Describe() : Reason;

	if (!GameplayCamera.IsValid() || IsShowingGameplay())
	{
		ShowGameplay(Camera, CameraBlend, CameraReason);
		return;
	}

	// A cutscene or a fixed shot is in view: returning to gameplay will go to this camera.
	if (!InterruptedCamera.IsValid())
	{
		InterruptedCamera = GameplayCamera;
	}
	GameplayCamera = Camera;
	RecordEvent(this, FString::Printf(TEXT("During another shot: back to gameplay goes to %s (%s)"), *Describe(Camera), *CameraReason));
}

void UKzCameraDirector::ShowGameplay(AActor* Camera, const FViewTargetTransitionParams& Blend, const FString& Reason, bool bPlayerJumped)
{
	if (!Camera) return;

	GameplayCamera = Camera;
	InterruptedCamera.Reset();
	Show(Camera, Blend, Reason, bPlayerJumped);
}

void UKzCameraDirector::Show(AActor* Camera, const FViewTargetTransitionParams& Blend, const FString& Reason, bool bPlayerJumped)
{
	// In the editor there is no view to set: the chosen camera feeds the stand-in's preview.
	APlayerController* PlayerController = GetPlayerController();
	if (!Camera || (!PlayerController && GetWorld()->IsGameWorld())) return;

	// From one gameplay camera to another, the new one takes over the memory of the one on screen and blends in by itself, round the
	// focus. The engine's blend, straight from one view to the other, is left to the shots without a rig.
	const APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;
	const AActor* Shown = CameraManager && !CameraManager->PendingViewTarget.Target ? CameraManager->GetViewTarget() : nullptr;
	UKzCameraRigComponent* ShownRig = Shown && !bPlayerJumped ? Shown->FindComponentByClass<UKzCameraRigComponent>() : nullptr;
	bool bRigBlend = false;

	// Awake and in place before the blend reads its view.
	if (UKzCameraRigComponent* Rig = Camera->FindComponentByClass<UKzCameraRigComponent>())
	{
		if (ShownRig == Rig)
		{
			ShownRig = nullptr;
		}
		bRigBlend = ShownRig && Blend.BlendTime > 0.0f;
		if (bRigBlend)
		{
			Rig->BlendFrom(CameraManager->GetCameraCacheView(), Blend);
		}
		Rig->Wake(bPlayerJumped, ShownRig);
	}

	if (PlayerController)
	{
		PlayerController->SetViewTarget(Camera, bRigBlend ? FViewTargetTransitionParams() : Blend);
	}

	LastSwitch = { GetWorld()->GetTimeSeconds(), Reason };
	const FString How = Blend.BlendTime > 0.0f ? FString::Printf(TEXT("Blend %.1f s%s to"), Blend.BlendTime, bRigBlend ? TEXT(" round the focus") : TEXT("")) : FString(TEXT("Cut to"));
	RecordEvent(this, FString::Printf(TEXT("%s %s (%s)"), *How, *Describe(Camera), *Reason));
}

FString UKzCameraDirector::SetBaseCameraFor(const FVector& Location)
{
	const AKzCameraZone* Zone = FindZone(this, Location);
	CurrentZone = Zone;

	const bool bZoneCamera = Zone && Zone->Camera;
	const FString Reason = bZoneCamera ? FString::Printf(TEXT("the player is in %s"), *Describe(Zone)) : FString(TEXT("nearest to the player, in no zone"));
	SetBaseCamera(bZoneCamera ? Zone->Camera.Get() : FindNearestCamera(this, Location), Reason);
	return Reason;
}

void UKzCameraDirector::SelectCamera()
{
	const AActor* Player = GetPlayer();
	if (!Player) return;

	const FString Reason = SetBaseCameraFor(Player->GetTargetLocation());
	const FHeldCamera* Held = GetWinningHold();
	ShowGameplay(Held ? Held->Camera.Get() : BaseCamera.Get(), FViewTargetTransitionParams(), Held ? Held->Describe() : Reason, true);
}

void UKzCameraDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// In the editor there is no camera manager: the stand-in plays the player, and nothing but gameplay is ever shown.
	const bool bGame = GetWorld()->IsGameWorld();
	APlayerController* PlayerController = GetPlayerController();
	const APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;
	const AActor* Player = GetPlayer();
	if (bGame && PlayerController)
	{
		ShareView(PlayerController);
	}
	if (!bGame && !Player)
	{
		// The stand-in is gone: every camera previews on its own again.
		LastPlayer.Reset();
		UpdateEditorRigs(nullptr);
		return;
	}
	if (!Player || (bGame && !CameraManager)) return;

	const FVector Location = Player->GetTargetLocation();
	const bool bNewPlayer = Player != LastPlayer.Get();
	const bool bJumped = bNewPlayer || (TeleportDistance > 0.0f && FVector::DistSquared(Location, LastPlayerLocation) > FMath::Square(TeleportDistance));

	// Cameras held by something that went away without releasing them, or that went away themselves.
	FViewTargetTransitionParams LostBlend;
	const bool bLostHold = HeldCameras.RemoveAll([&LostBlend](const FHeldCamera& Held)
	{
		const bool bLost = !Held.Source.IsValid() || !Held.Camera.IsValid();
		if (bLost)
		{
			LostBlend = Held.Blend;
		}
		return bLost;
	}) > 0;

	if (bJumped)
	{
		RecordEvent(this, bNewPlayer
			? FString::Printf(TEXT("Player is %s"), *Describe(Player))
			: FString::Printf(TEXT("Player jumped %.0f cm"), FVector::Dist(Location, LastPlayerLocation)));
		LastPlayer = Player;
		LastPlayerLocation = Location;
		if (bNewPlayer || !GameplayCamera.IsValid() || IsShowingGameplay())
		{
			// Play start, a respawn or a teleport: cut to the camera for where the player is now.
			SelectCamera();
		}
		else
		{
			// A cutscene took the player elsewhere: its shot stays, and going back to gameplay goes to the camera there.
			bJumpedUnseen = true;
			UpdateGameplayCamera(FViewTargetTransitionParams(), SetBaseCameraFor(Location));
		}
	}
	else
	{
		if (bLostHold)
		{
			UpdateGameplayCamera(LostBlend, TEXT("whoever held the other is gone"));
		}

		// Entering a zone switches to its camera, unless another is held over it; leaving every zone keeps the current one. In game, the zone
		// is where the middle of the players the camera in view follows is, so the group changes camera together.
		const UKzCameraRigComponent* Rig = bGame && GameplayCamera.IsValid() ? GameplayCamera->FindComponentByClass<UKzCameraRigComponent>() : nullptr;
		const AKzCameraZone* Zone = FindZone(this, Rig && Rig->IsAwake() && Rig->bTargetPlayerPawn ? Rig->GetTargetLocation() : Location);
		if (Zone != CurrentZone.Get())
		{
			CurrentZone = Zone;
			if (Zone && Zone->Camera)
			{
				SetBaseCamera(Zone->Camera, Describe(Zone));
			}
			UpdateGameplayCamera(Zone ? Zone->Blend : FViewTargetTransitionParams(), Describe(Zone));
		}
		LastPlayerLocation = Location;
	}

	if (CameraManager)
	{
		UpdateRigs(CameraManager);

		// A sequence went back to the camera there was when it began: on to the one that took its place since.
		if (InterruptedCamera.IsValid() && InterruptedCamera != GameplayCamera && CameraManager->GetViewTarget() == InterruptedCamera.Get())
		{
			ShowGameplay(GameplayCamera.Get(), FViewTargetTransitionParams(), TEXT("changed during another shot"), bJumpedUnseen);
		}
		bJumpedUnseen &= !IsShowingGameplay();
	}
	else
	{
		UpdateEditorRigs(Player);
	}
}

void UKzCameraDirector::UpdateEditorRigs(const AActor* Player) const
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this);
	if (!Registry) return;

	TArray<UKzCameraRigComponent*, TInlineAllocator<8>> Rigs;
	Registry->ForEach<UKzCameraRigComponent>([&Rigs](UKzCameraRigComponent* Rig) { Rigs.Add(Rig); });

	for (UKzCameraRigComponent* Rig : Rigs)
	{
		if (!Player)
		{
			Rig->Wake();
			continue;
		}
		if (Rig->GetTarget() != Player) continue;

		if (Rig->GetOwner() == GameplayCamera.Get())
		{
			Rig->Wake();
		}
		else if (Rig->IsAwake())
		{
			Rig->Sleep();
		}
	}
}

void UKzCameraDirector::PlayImpulse(UObject* Source, const FKzCameraImpulse& Impulse)
{
	const APlayerController* PlayerController = GetPlayerController();
	const APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;
	if (!CameraManager) return;

	const AActor* Camera = CameraManager->PendingViewTarget.Target ? CameraManager->PendingViewTarget.Target.Get() : CameraManager->GetViewTarget();
	if (UKzCameraRigComponent* Rig = Camera ? Camera->FindComponentByClass<UKzCameraRigComponent>() : nullptr)
	{
		Rig->PlayImpulse(Source, Impulse);
	}
}

bool UKzCameraDirector::IsShowing(const AActor* Camera) const
{
	const APlayerController* PlayerController = GetPlayerController();
	const APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;
	return Camera && CameraManager && (CameraManager->GetViewTarget() == Camera || CameraManager->PendingViewTarget.Target == Camera);
}

bool UKzCameraDirector::IsShowingGameplay() const
{
	// In the editor there is no player, and nothing but gameplay is ever shown.
	return !GetPlayerController() || IsShowing(GameplayCamera.Get());
}

void UKzCameraDirector::UpdateRigs(const APlayerCameraManager* CameraManager) const
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this);
	if (!Registry) return;

	// Gathered first: waking a rig updates it, and its update walks the registry too.
	TArray<UKzCameraRigComponent*, TInlineAllocator<8>> Rigs;
	Registry->ForEach<UKzCameraRigComponent>([&Rigs](UKzCameraRigComponent* Rig) { Rigs.Add(Rig); });

	const AActor* ViewTarget = CameraManager->GetViewTarget();
	const AActor* PendingTarget = CameraManager->PendingViewTarget.Target;

	for (UKzCameraRigComponent* Rig : Rigs)
	{
		const AActor* Owner = Rig->GetOwner();
		if (Owner == ViewTarget || Owner == PendingTarget)
		{
			Rig->Wake(bJumpedUnseen && Owner == GameplayCamera.Get());
		}
		else if (Rig->IsAwake())
		{
			Rig->Sleep();
		}
	}
}

void UKzCameraDirector::ShareView(const APlayerController* PlayerController) const
{
	// Split screen gives every player a view of its own, which would need a rig per player: they keep theirs
	if (!IsViewShared(GetWorld())) return;

	// The camera a blend goes to, from its start: what they see is the first player's blend, and they already move by the new camera
	const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager;
	AActor* ViewTarget = CameraManager && CameraManager->PendingViewTarget.Target ? CameraManager->PendingViewTarget.Target.Get() : PlayerController->GetViewTarget();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Other = It->Get();
		if (Other && Other != PlayerController && Other->IsLocalController() && Other->GetViewTarget() != ViewTarget)
		{
			Other->SetViewTarget(ViewTarget);
		}
	}
}

const AKzCameraZone* UKzCameraDirector::FindZone(const UObject* WorldContextObject, const FVector& Location)
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(WorldContextObject);
	if (!Registry) return nullptr;

	const AKzCameraZone* Best = nullptr;
	double BestSize = 0.0;

	Registry->ForEach<AKzCameraZone>([&](const AKzCameraZone* Zone)
	{
		if (!Zone->Contains(Location)) return;

		const double Size = Zone->GetSize();
		if (!Best || Zone->Priority > Best->Priority || (Zone->Priority == Best->Priority && Size < BestSize))
		{
			Best = Zone;
			BestSize = Size;
		}
	});

	return Best;
}

AActor* UKzCameraDirector::FindNearestCamera(const UObject* WorldContextObject, const FVector& Location)
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(WorldContextObject);
	if (!Registry) return nullptr;

	AActor* Nearest = nullptr;
	double NearestDistance = TNumericLimits<double>::Max();

	Registry->ForEach<UKzCameraRigComponent>([&](const UKzCameraRigComponent* Rig)
	{
		const double Distance = Rig->GetDistanceTo(Location);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Rig->GetOwner();
		}
	});

	return Nearest;
}

bool UKzCameraDirector::IsViewShared(const UWorld* World)
{
	const UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	return Viewport && Viewport->GetCurrentSplitscreenConfiguration() == ESplitScreenType::None;
}