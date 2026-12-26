// Copyright 2026 kirzo

#include "Camera/KzCameraRigComponent.h"
#include "Actors/KzStandIn.h"
#include "Camera/CameraComponent.h"
#include "Camera/KzCameraDirector.h"
#include "Camera/KzCameraMarker.h"
#include "Camera/KzCameraModule.h"
#include "Camera/KzCameraProfile.h"
#include "Camera/KzCameraVolume.h"
#include "CineCameraComponent.h"
#include "Components/KzSplineFollowerComponent.h"
#include "Components/SplineComponent.h"
#include "Core/KzRegistrySubsystem.h"
#include "DrawDebugHelpers.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"

uint64 UKzCameraRigComponent::DebuggerFrame = 0;

namespace
{
	/** A module copied for one rig: never saved or copied along with it. */
	UKzCameraModule* CopyModule(UKzCameraModule* Module, UObject* Outer)
	{
		UKzCameraModule* Copy = DuplicateObject(Module, Outer);
		Copy->SetFlags(RF_Transient);
		return Copy;
	}

	/**
	 * Own modules first, then the profile's kinds they don't have. Every profile module is copied into Outer, so rigs don't share
	 * their memory and they resolve points against the camera, not the asset; own modules only when they have state and bCopyOwnWithState.
	 */
	void ResolveModules(const UKzCameraProfile* Profile, const TArray<TObjectPtr<UKzCameraModule>>& Own, bool bCopyOwnWithState, UObject* Outer, TArray<TObjectPtr<UKzCameraModule>>& Out)
	{
		Out.Reset();
		for (UKzCameraModule* Module : Own)
		{
			if (Module)
			{
				Out.Add(bCopyOwnWithState && Module->HasState() ? CopyModule(Module, Outer) : Module);
			}
		}

		if (!Profile) return;

		for (UKzCameraModule* Module : Profile->Modules)
		{
			const UClass* SlotClass = Module ? Module->GetSlotClass() : nullptr;
			if (SlotClass && !Out.ContainsByPredicate([SlotClass](const UKzCameraModule* Other) { return Other->GetSlotClass() == SlotClass; }))
			{
				Out.Add(CopyModule(Module, Outer));
			}
		}
	}

	/** The layer settings a level source has now, to take them again once edited. Layers from Blueprint keep the ones they were pushed with. */
	const FKzCameraLayerSettings* FindSourceSettings(const UObject* Source)
	{
		if (const AKzCameraVolume* Volume = Cast<AKzCameraVolume>(Source)) return &Volume->Layer;
		if (const AKzCameraMarker* Marker = Cast<AKzCameraMarker>(Source)) return &Marker->Layer;
		return nullptr;
	}
}

UKzCameraRigComponent::UKzCameraRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bTickInEditor = true;
	bAutoActivate = true;
}

void UKzCameraRigComponent::OnRegister()
{
	Super::OnRegister();

	bPendingTeleport = true;
	bBaseModulesChanged = true;
	Camera.Reset();

#if WITH_EDITOR
	// Editing a profile, a volume or a marker changes what an active layer brings, at once.
	ObjectChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddUObject(this, &UKzCameraRigComponent::OnObjectChanged);
#endif

	// A follower that moves on its own leaves the root before the rig hangs from it.
	Follower = GetOwner() ? GetOwner()->FindComponentByClass<UKzSplineFollowerComponent>() : nullptr;
	if (Follower.IsValid())
	{
		AddTickPrerequisiteComponent(Follower.Get());
	}

	// The camera director looks here for the cameras it can switch to.
	if (UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this))
	{
		Registry->Register(this);
	}
}

void UKzCameraRigComponent::OnUnregister()
{
#if WITH_EDITOR
	FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(ObjectChangedHandle);
#endif

	if (UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this))
	{
		Registry->Unregister(this);
	}

	Super::OnUnregister();
}

void UKzCameraRigComponent::BeginPlay()
{
	Super::BeginPlay();

	// The camera director wakes the rig when it comes into view.
	Sleep();
}

void UKzCameraRigComponent::Wake(bool bTargetJumped, UKzCameraRigComponent* From)
{
	if (IsAwake()) return;

	bPendingTeleport = true;
	if (From && !bTargetJumped)
	{
		// Each module with memory goes on from the one of its kind From had in effect, or starts afresh if From had none.
		RefreshModules();
		const TArray<FLayer*> FromLayers = From->GetLayers();
		auto TakeOver = [From, &FromLayers](UKzCameraModule* Module)
		{
			if (!Module || !Module->HasState()) return;

			const UClass* SlotClass = Module->GetSlotClass();
			auto FindIn = [SlotClass](const TArray<TObjectPtr<UKzCameraModule>>& InModules) -> const UKzCameraModule*
			{
				const TObjectPtr<UKzCameraModule>* Found = InModules.FindByPredicate([SlotClass](const UKzCameraModule* Other) { return Other && Other->GetSlotClass() == SlotClass; });
				return Found ? Found->Get() : nullptr;
			};

			const UKzCameraModule* Source = FindIn(From->BaseModules);
			for (const FLayer* Layer : FromLayers)
			{
				const UKzCameraModule* LayerModule = Layer->Weight > 0.0f && !Layer->bImpulse ? FindIn(Layer->Modules) : nullptr;
				Source = LayerModule ? LayerModule : Source;
			}
			Module->InheritState(Source);
		};

		for (UKzCameraModule* Module : BaseModules)
		{
			TakeOver(Module);
		}
		Layers.ForEach([&TakeOver](FLayer& Layer)
		{
			for (UKzCameraModule* Module : Layer.Modules)
			{
				TakeOver(Module);
			}
		});

		// Their memory was kept in that camera's view, which is the one on screen, not the one this camera had when it went to sleep.
		LastView = From->LastView;
		bPendingTakeOver = true;
	}

	if (bTargetJumped)
	{
		// Read as a new target, so the volumes apply by where it is.
		LastTarget.Reset();
	}
	else
	{
		// The camera only comes into view: the target didn't jump while the rig slept, and the volumes it is in belong to the camera that saw it enter.
		const TArray<AActor*> Targets = GetTargets();
		LastTarget = Targets.IsEmpty() ? nullptr : Targets[0];
		LastTargetLocation = Targets.IsEmpty() ? LastTargetLocation : GetTargetsCenter(Targets);
		bWokeClean = true;
	}

	SetComponentTickEnabled(true);
	UpdateRig(0.0f);
}

void UKzCameraRigComponent::Sleep()
{
	SetComponentTickEnabled(false);
	StopImpulses();
	BlendIn = FBlendIn();
}

void UKzCameraRigComponent::BlendFrom(const FMinimalViewInfo& View, const FViewTargetTransitionParams& Blend)
{
	BlendIn = FBlendIn();
	BlendIn.Params = Blend;
	BlendIn.View = View;
}

void UKzCameraRigComponent::ApplyBlendIn(FKzCameraPose& Pose, float DeltaTime)
{
	if (!IsBlendingIn()) return;

	BlendIn.Elapsed += DeltaTime;
	const FRotator FromRotation = BlendIn.View.Rotation;
	if (!BlendIn.FocusInView)
	{
		BlendIn.FocusInView = FromRotation.UnrotateVector(Pose.Focus - BlendIn.View.Location);
	}

	// Each axis turns the short way, as the engine blends, so no roll comes in; the camera then stands where the focus shows where it should.
	const float Alpha = BlendIn.Params.GetBlendAlpha(FMath::Clamp(BlendIn.Elapsed / BlendIn.Params.BlendTime, 0.0f, 1.0f));
	const FRotator Rotation = FromRotation + (Pose.Rotation - FromRotation).GetNormalized() * Alpha;
	const FVector FocusInView = FMath::Lerp(BlendIn.FocusInView.GetValue(), Pose.Rotation.UnrotateVector(Pose.Focus - Pose.Location), static_cast<double>(Alpha));

	Pose.Location = Pose.Focus - Rotation.RotateVector(FocusInView);
	Pose.Rotation = Rotation;
	Pose.FieldOfView = FMath::Lerp(BlendIn.View.FOV, Pose.FieldOfView, Alpha);
}

float UKzCameraRigComponent::GetDistanceTo(const FVector& Location) const
{
	const UKzSplineFollowerComponent* SplineFollower = Follower.Get();
	if (const USplineComponent* Spline = SplineFollower ? SplineFollower->GetSpline() : nullptr)
	{
		const float Distance = UKzSplineFollowerComponent::FindClosestDistance(Spline, Location, SplineFollower->IgnoredAxes);
		return FVector::Dist(Location, Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World));
	}

	const USceneComponent* Parent = GetAttachParent();
	return FVector::Dist(Location, Parent ? Parent->GetComponentLocation() : GetOwner()->GetActorLocation());
}

void UKzCameraRigComponent::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);

	// Layer modules live outside any UPROPERTY: shared ones belong to their source, stateful copies to the rig.
	UKzCameraRigComponent* Rig = CastChecked<UKzCameraRigComponent>(InThis);
	Rig->Layers.ForEach([&Collector](FLayer& Layer)
	{
		Collector.AddReferencedObjects(Layer.Modules);
		Collector.AddReferencedObject(Layer.Settings.Profile);
		Collector.AddReferencedObjects(Layer.Settings.Modules);
	});

	for (FPlayingImpulse& Playing : Rig->Impulses)
	{
		Collector.AddReferencedObject(Playing.Impulse.Module);
		Collector.AddReferencedObject(Playing.Impulse.Curve.ExternalCurve);
	}
}

void UKzCameraRigComponent::PushLayer(UObject* Source, const FKzCameraLayerSettings& Settings, bool bSnap)
{
	if (!Source) return;

	FLayer Layer;
	Layer.Settings = Settings;
	ResolveModules(Settings.Profile, Settings.Modules, true, this, Layer.Modules);

	const float BlendTime = Settings.bOverrideBlendTime ? Settings.BlendTime : DefaultBlendTime;
	if (!Layers.IsActive(Source) && GetWorld() && GetWorld()->IsGameWorld())
	{
		UKzCameraDirector::RecordEvent(this, FString::Printf(TEXT("%s: + %s, priority %d%s, %s"), *UKzCameraDirector::Describe(this), *UKzCameraDirector::Describe(Source),
			Settings.Priority, Settings.bClearPrevious ? TEXT(", clears previous") : TEXT(""), bSnap ? TEXT("at once") : *FString::Printf(TEXT("%.1f s"), BlendTime)));
	}

	Layers.Push(Source, MoveTemp(Layer), Settings.Priority, BlendTime, Settings.bClearPrevious, bSnap);
}

void UKzCameraRigComponent::PopLayer(UObject* Source, bool bSnap)
{
	const FLayer* Layer = Layers.Find(Source);
	if (Layer && !Layer->bRemoving && GetWorld() && GetWorld()->IsGameWorld())
	{
		UKzCameraDirector::RecordEvent(this, FString::Printf(TEXT("%s: - %s, %s"), *UKzCameraDirector::Describe(this), *UKzCameraDirector::Describe(Source),
			bSnap ? TEXT("at once") : *FString::Printf(TEXT("%.1f s"), Layer->BlendTime)));
	}

	Layers.Pop(Source, bSnap);
}

void UKzCameraRigComponent::SetLayerAlpha(UObject* Source, float Alpha)
{
	Layers.SetAlpha(Source, Alpha);
}

void UKzCameraRigComponent::PlayImpulse(UObject* Source, const FKzCameraImpulse& Impulse)
{
	if (!Source || !Impulse.IsSet() || !IsAwake()) return;

	// On top of every layer, as it only lasts a moment; the curve does the blending.
	// The module is the layer's key, so the impulses of one source play side by side.
	UKzCameraModule* Module = Impulse.Module;
	FKzCameraLayerSettings Settings;
	Settings.Modules.Add(Module);
	Settings.Priority = TNumericLimits<int32>::Max();
	PushLayer(Module, Settings, true);
	if (FLayer* Layer = Layers.Find(Module))
	{
		Layer->bImpulse = true;
	}
	SetLayerAlpha(Module, Impulse.GetAlpha(0.0f));

	FPlayingImpulse* Playing = Impulses.FindByPredicate([Module](const FPlayingImpulse& Other) { return Other.Impulse.Module == Module; });
	if (!Playing)
	{
		Playing = &Impulses.AddDefaulted_GetRef();
	}
	Playing->Source = Source;
	Playing->Impulse = Impulse;
	Playing->Elapsed = 0.0f;
}

void UKzCameraRigComponent::UpdateImpulses(float DeltaTime)
{
	for (int32 Index = Impulses.Num() - 1; Index >= 0; --Index)
	{
		FPlayingImpulse& Playing = Impulses[Index];
		UKzCameraModule* Module = Playing.Impulse.Module;
		Playing.Elapsed += DeltaTime;

		if (!Layers.IsActive(Module))
		{
			Impulses.RemoveAtSwap(Index);
		}
		else if (!Playing.Source.IsValid() || Playing.Elapsed >= Playing.Impulse.Duration)
		{
			PopLayer(Module, true);
			Impulses.RemoveAtSwap(Index);
		}
		else
		{
			SetLayerAlpha(Module, Playing.Impulse.GetAlpha(Playing.Elapsed / Playing.Impulse.Duration));
		}
	}
}

void UKzCameraRigComponent::StopImpulses()
{
	for (const FPlayingImpulse& Playing : Impulses)
	{
		PopLayer(Playing.Impulse.Module, true);
	}
	Impulses.Reset();
}

AActor* UKzCameraRigComponent::GetTarget() const
{
	const UWorld* World = GetWorld();
	if (bTargetPlayerPawn && World && World->IsGameWorld())
	{
		const APlayerController* PlayerController = World->GetFirstPlayerController();
		return PlayerController ? PlayerController->GetPawn() : nullptr;
	}

	if (Target || !World || World->IsGameWorld())
	{
		return Target;
	}

	// In the editor without a target, the stand-in nearest where the camera hangs, so one stand-in previews every camera.
	AActor* Nearest = nullptr;
	if (UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this))
	{
		float NearestDistance = TNumericLimits<float>::Max();
		Registry->ForEach<AKzStandIn>([this, &Nearest, &NearestDistance](AKzStandIn* StandIn)
		{
			const float Distance = GetDistanceTo(StandIn->GetTargetLocation());
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = StandIn;
			}
		});
	}
	return Nearest;
}

TArray<AActor*> UKzCameraRigComponent::GetTargets() const
{
	TArray<AActor*> Result;
	if (AActor* First = GetTarget())
	{
		Result.Add(First);
	}

	// Split screen leaves the other players to cameras of their own.
	const UWorld* World = GetWorld();
	if (!bTargetPlayerPawn || !World || !World->IsGameWorld() || !UKzCameraDirector::IsViewShared(World)) return Result;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PlayerController = It->Get();
		if (APawn* Pawn = PlayerController && PlayerController->IsLocalController() ? PlayerController->GetPawn() : nullptr)
		{
			Result.AddUnique(Pawn);
		}
	}
	return Result;
}

FVector UKzCameraRigComponent::GetTargetsCenter(const TArray<AActor*>& InTargets) const
{
	const FQuat Axes = LastView.Rotation.Quaternion();
	FBox Box(ForceInit);
	for (const AActor* Each : InTargets)
	{
		Box += Axes.UnrotateVector(Each->GetTargetLocation());
	}
	return Axes.RotateVector(Box.GetCenter());
}

UCameraComponent* UKzCameraRigComponent::FindCamera()
{
	if (!Camera.IsValid())
	{
		TArray<USceneComponent*> Children;
		GetChildrenComponents(true, Children);

		for (USceneComponent* Child : Children)
		{
			if (UCameraComponent* Found = Cast<UCameraComponent>(Child))
			{
				Camera = Found;
				break;
			}
		}
	}

	return Camera.Get();
}

void UKzCameraRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// In real time: a world slowed down, such as by a slow motion, still has the camera follow at its own pace
	const AWorldSettings* WorldSettings = GetWorld() ? GetWorld()->GetWorldSettings(false, false) : nullptr;
	const float WorldDilation = WorldSettings ? WorldSettings->GetEffectiveTimeDilation() : 1.0f;
	if (WorldDilation > UE_SMALL_NUMBER)
	{
		DeltaTime /= WorldDilation;
	}

	UpdateRig(DeltaTime);
}

void UKzCameraRigComponent::RefreshModules()
{
	if (bBaseModulesChanged)
	{
		bBaseModulesChanged = false;
		ResolveModules(Profile, Modules, false, this, BaseModules);
	}

	Layers.ForEach([this](FLayer& Layer)
	{
		if (!Layer.bModulesChanged) return;
		Layer.bModulesChanged = false;

		if (const FKzCameraLayerSettings* Current = FindSourceSettings(Layer.Source.Get()))
		{
			Layer.Settings = *Current;
		}
		ResolveModules(Layer.Settings.Profile, Layer.Settings.Modules, true, this, Layer.Modules);
	});
}

#if WITH_EDITOR
void UKzCameraRigComponent::OnObjectChanged(UObject* Object, FPropertyChangedEvent& Event)
{
	if (!Object) return;

	// The object itself or something in it, such as a module of a profile or of a volume's layer.
	const auto Touches = [Object](const UObject* Owner) { return Owner && (Object == Owner || Object->IsIn(Owner)); };

	bBaseModulesChanged |= Touches(this) || Touches(Profile);
	Layers.ForEach([&Touches](FLayer& Layer)
	{
		Layer.bModulesChanged |= Touches(Layer.Source.Get()) || Touches(Layer.Settings.Profile);
	});
}
#endif

void UKzCameraRigComponent::UpdateRig(float DeltaTime)
{
	RefreshModules();
	++UpdateCount;

	UCameraComponent* CameraComponent = FindCamera();
	UKzSplineFollowerComponent* SplineFollower = Follower.Get();
	const USceneComponent* Parent = GetAttachParent();

	const TArray<AActor*> Targets = GetTargets();

	FKzCameraContext Context;
	Context.Rig = this;
	Context.Follower = SplineFollower;
	Context.Targets.Append(Targets);
	Context.Target = Targets.IsEmpty() ? nullptr : Targets[0];
	Context.DeltaTime = DeltaTime;
	Context.CameraRelative = CameraComponent ? CameraComponent->GetRelativeTransform() : FTransform::Identity;
	Context.Anchor = Parent ? Parent->GetComponentTransform() : GetOwner()->GetActorTransform();
	Context.Reference = Context.Anchor;
	Context.Rest = LastRest;
	Context.LastView = LastView;
	// Where to follow the targets: the middle of them, each at its location, or for a stand-in the middle of the character it stands for.
	Context.TargetLocation = Targets.IsEmpty() ? Context.Anchor.GetLocation() : GetTargetsCenter(Targets);

	// A first target that changes, or a middle that jumps too far, teleports the camera; a player joining or leaving the group doesn't.
	const bool bTargetJumped = Context.Target.Get() != LastTarget.Get()
		|| (TeleportDistance > 0.0f && FVector::DistSquared(Context.TargetLocation, LastTargetLocation) > FMath::Square(TeleportDistance));
	// Woken to take over from another camera, the modules go on with its memory: only the follower and the layers snap.
	const bool bWoke = bPendingTeleport;
	Context.bTeleport = (bPendingTeleport && !bPendingTakeOver) || bTargetJumped;
	bPendingTeleport = false;
	bPendingTakeOver = false;
	LastTarget = Context.Target.Get();
	LastTargetLocation = Context.TargetLocation;

	// The editor previews where the camera settles, without time blends.
	const bool bSnap = bWoke || Context.bTeleport || !GetWorld()->IsGameWorld();

	if (Context.Target)
	{
		UpdateVolumes(Context.TargetLocation, bSnap, bTargetJumped);
	}
	UpdateImpulses(DeltaTime);
	Layers.Update(DeltaTime, bSnap);

	TArray<FDebugSlot> DebugSlots;
	TArray<FDebugSlot>* Debug = ShouldDrawDebug() ? &DebugSlots : nullptr;

	// Focus: what the camera follows.
	FKzCameraPose Pose;
	Pose.Focus = Context.TargetLocation;
	Pose.FieldOfView = FieldOfView;
	EvaluateStages(EKzCameraStage::Track, EKzCameraStage::Smooth, Context, Pose, Layers.GetOrdered(), Debug);

	// A driven follower takes the focus onto its spline and moves the root; the markers it crosses may add or remove layers.
	if (SplineFollower && SplineFollower->Mode == EKzSplineFollowMode::Driven && Context.Target)
	{
		SplineFollower->ProjectTo(Pose.Focus, bWoke || Context.bTeleport, DeltaTime);
		Context.Anchor = Parent ? Parent->GetComponentTransform() : GetOwner()->GetActorTransform();
		Context.Reference = Context.Anchor;
	}

	const TArray<FLayer*> OrderedLayers = Layers.GetOrdered();

	// Anchor: where the camera hangs from, keeping its authored offset.
	const FTransform HangingTransform = Context.CameraRelative * Context.Anchor;
	Pose.Location = HangingTransform.GetLocation();
	Pose.Rotation = HangingTransform.Rotator();
	EvaluateStages(EKzCameraStage::Anchor, EKzCameraStage::Anchor, Context, Pose, OrderedLayers, Debug);

	// The point the anchor modules left the camera hanging from, and where it points from there before aiming.
	Context.Reference = Context.CameraRelative.Inverse() * FTransform(Pose.Rotation, Pose.Location);
	Context.Rest = Pose.Rotation;

	// Aimed once from where the camera hangs, so the modules that move it have this frame's view; the aim runs again from where they leave it.
	FKzCameraPose Aimed = Pose;
	EvaluateStages(EKzCameraStage::Aim, EKzCameraStage::Rotation, Context, Aimed, OrderedLayers, nullptr);
	Context.View = Aimed.Rotation;

	EvaluateStages(EKzCameraStage::Position, EKzCameraStage::Lens, Context, Pose, OrderedLayers, Debug);

	// The modules see the camera's own view next frame, not the one it blends in from.
	LastView.Location = Pose.Location;
	LastView.Rotation = Pose.Rotation;
	LastView.FOV = Pose.FieldOfView;
	LastView.AspectRatio = CameraComponent ? CameraComponent->AspectRatio : 16.0f / 9.0f;

	ApplyBlendIn(Pose, DeltaTime);
	ApplyPose(Pose, CameraComponent);
	UpdateStandInPreview(Cast<AKzStandIn>(Context.Target), CameraComponent);

	LastPose = Pose;
	LastRest = Context.Rest;

	if (Debug)
	{
		DrawDebug(Context, Pose, DebugSlots);
	}
}

void UKzCameraRigComponent::UpdateVolumes(const FVector& TargetLocation, bool bSnap, bool bReread)
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this);
	if (!Registry) return;

	// Reread after a jump (start, respawn) or in the editor's preview: the volumes apply by where the target is, and nothing else.
	const bool bWoke = bWokeClean && !bReread;
	bWokeClean = false;
	if (bReread)
	{
		IgnoredVolumes.Reset();
	}

	Registry->ForEach<AKzCameraVolume>([&](AKzCameraVolume* Volume)
	{
		const float Alpha = Volume->GetAlpha(TargetLocation);
		const bool bActive = Layers.IsActive(Volume);
		const bool bInside = Volume->Contains(TargetLocation);

		// A progressive volume already blends in space, so it adds no time blend on top.
		const bool bVolumeSnap = bSnap || Volume->bProgressive;

		// Woken into view, the rig leaves the volumes the target is inside to the camera that saw it enter, until it walks out of them.
		if (!bInside)
		{
			IgnoredVolumes.Remove(Volume);
		}
		else if (bWoke && !bActive)
		{
			IgnoredVolumes.Add(Volume);
		}

		if (bActive)
		{
			if (Alpha > 0.0f)
			{
				SetLayerAlpha(Volume, Alpha);
			}
			// Walked out past its exit, a volume keeps its layer; on a reread, the alpha alone decides.
			else if (bReread || !Volume->Keeps(TargetLocation))
			{
				PopLayer(Volume, bVolumeSnap);
			}
		}
		// Walking, a layer comes in by going inside the volume, not by reaching past its exit some other way; on a reread, by the alpha alone.
		else if (Alpha > 0.0f && (bReread || (bInside && !IgnoredVolumes.Contains(Volume))))
		{
			PushLayer(Volume, Volume->Layer, bVolumeSnap);
			SetLayerAlpha(Volume, Alpha);
		}
	});
}

void UKzCameraRigComponent::EvaluateStages(EKzCameraStage First, EKzCameraStage Last, const FKzCameraContext& Context, FKzCameraPose& Pose, const TArray<FLayer*>& OrderedLayers, TArray<FDebugSlot>* DebugSlots) const
{
	struct FSlot
	{
		UClass* Class;
		EKzCameraStage Stage;
	};

	TArray<FSlot, TInlineAllocator<16>> Slots;
	auto AddSlots = [&Slots, First, Last](const TArray<TObjectPtr<UKzCameraModule>>& InModules)
	{
		for (const UKzCameraModule* Module : InModules)
		{
			if (!Module) continue;

			const EKzCameraStage Stage = Module->GetStage();
			if (Stage < First || Stage > Last) continue;

			UClass* SlotClass = Module->GetSlotClass();
			if (!Slots.ContainsByPredicate([SlotClass](const FSlot& Slot) { return Slot.Class == SlotClass; }))
			{
				Slots.Add({ SlotClass, Stage });
			}
		}
	};

	AddSlots(BaseModules);
	for (const FLayer* Layer : OrderedLayers)
	{
		AddSlots(Layer->Modules);
	}

	Slots.StableSort([](const FSlot& A, const FSlot& B) { return A.Stage < B.Stage; });

	for (const FSlot& Slot : Slots)
	{
		const FKzCameraPose In = Pose;
		const UKzCameraModule* Top = nullptr;
		Pose = EvaluateSlot(Slot.Class, Context, Pose, OrderedLayers, Top);

		if (DebugSlots && Top)
		{
			DebugSlots->Add({ Top, In, Pose });
		}
	}
}

FKzCameraPose UKzCameraRigComponent::EvaluateSlot(const UClass* SlotClass, const FKzCameraContext& Context, const FKzCameraPose& Pose, const TArray<FLayer*>& OrderedLayers, const UKzCameraModule*& OutTop) const
{
	auto FindModule = [SlotClass](const TArray<TObjectPtr<UKzCameraModule>>& InModules) -> UKzCameraModule*
	{
		for (UKzCameraModule* Module : InModules)
		{
			if (Module && Module->GetSlotClass() == SlotClass)
			{
				return Module;
			}
		}
		return nullptr;
	};

	// Every module of the kind works from the same input, and the layers above blend over the ones below. An impulse works from what they leave, so it adds.
	UKzCameraModule* BaseModule = FindModule(BaseModules);
	FKzCameraPose Out = BaseModule ? BaseModule->Evaluate(Context, Pose) : Pose;
	OutTop = BaseModule;

	for (const FLayer* Layer : OrderedLayers)
	{
		if (Layer->Weight <= 0.0f) continue;

		if (UKzCameraModule* Module = FindModule(Layer->Modules))
		{
			// A copy that wasn't running, new or hidden until now, takes over the memory of the one below instead of starting afresh mid-blend.
			if (Module->HasState())
			{
				if (OutTop && !Layer->bImpulse && Module->LastUpdate + 1 < UpdateCount)
				{
					Module->InheritState(OutTop);
				}
				Module->LastUpdate = UpdateCount;
			}

			Out = FKzCameraPose::Blend(Out, Module->Evaluate(Context, Layer->bImpulse ? Out : Pose), Layer->Weight);
			OutTop = Module;
		}
	}

	return Out;
}

void UKzCameraRigComponent::UpdateStandInPreview(AKzStandIn* StandIn, UCameraComponent* CameraComponent) const
{
	if (!StandIn || !CameraComponent || GetWorld()->IsGameWorld()) return;

	// The camera the director chose for the stand-in, as it would in game.
	const UKzCameraDirector* Director = UKzCameraDirector::Get(this);
	if (Director && Director->GetGameplayCamera() == GetOwner())
	{
		FMinimalViewInfo View;
		CameraComponent->GetCameraView(0.0f, View);
		StandIn->SetPreviewView(View);
	}
}

void UKzCameraRigComponent::ApplyPose(const FKzCameraPose& Pose, UCameraComponent* CameraComponent)
{
	// The pose is the camera's; the rig takes it minus the camera's own offset, which stays as authored.
	const FTransform CameraRelative = CameraComponent ? CameraComponent->GetRelativeTransform() : FTransform::Identity;
	const FTransform RigTransform = CameraRelative.Inverse() * FTransform(Pose.Rotation, Pose.Location);
	SetWorldLocationAndRotation(RigTransform.GetLocation(), RigTransform.GetRotation());

	if (!CameraComponent) return;

	CameraComponent->SetFieldOfView(Pose.FieldOfView);

	UCineCameraComponent* CineCamera = Cast<UCineCameraComponent>(CameraComponent);
	if (CineCamera && Pose.FocusDistance > 0.0f)
	{
		CineCamera->FocusSettings.FocusMethod = ECameraFocusMethod::Manual;
		CineCamera->FocusSettings.ManualFocusDistance = Pose.FocusDistance;
		CineCamera->CurrentAperture = Pose.Aperture;
	}
}

bool UKzCameraRigComponent::ShouldDrawDebug() const
{
	bool bDraw = bDrawDebug || (DebuggerFrame > 0 && GFrameCounter <= DebuggerFrame + 1);
#if WITH_EDITOR
	bDraw |= !GetWorld()->IsGameWorld() && GetOwner()->IsSelectedInEditor();
#endif
	return bDraw;
}

void UKzCameraRigComponent::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& Pose, const TArray<FDebugSlot>& DebugSlots) const
{
	// The target, the focus and the line between them, which is how far behind or ahead the camera follows.
	constexpr float Thickness = 1.5f;
	const UWorld* World = GetWorld();
	DrawDebugSphere(World, Context.TargetLocation, 12.0f, 8, FColor::Red, false, -1.0f, SDPG_Foreground, Thickness);
	DrawDebugSphere(World, Pose.Focus, 18.0f, 8, FColor::Yellow, false, -1.0f, SDPG_Foreground, Thickness);
	DrawDebugLine(World, Context.TargetLocation, Pose.Focus, FColor::Yellow, false, -1.0f, SDPG_Foreground, Thickness);

	// Each kind of module as its layers blend it, drawn once by the top one.
	for (const FDebugSlot& Slot : DebugSlots)
	{
		Slot.Module->DrawDebug(Context, Slot.In, Slot.Out);
	}
}
