// Copyright 2026 kirzo

#include "Interaction/KzInteractorComponent.h"
#include "Interaction/KzInteractionSubsystem.h"
#include "Interaction/KzInteractionTags.h"
#include "Scoring/KzTargetScoringLibrary.h"
#include "Collision/KzGJK.h"
#include "Math/KzMath.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Net/UnrealNetwork.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

UKzInteractorComponent::UKzInteractorComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // We use timers
	ScanRate = 0.1f;

	// Standalone ignores this, so local play pays nothing for it
	SetIsReplicatedByDefault(true);

	// Defaults, not hardcoding: the plugin's own pieces find each other, and a game can still repoint them
	InteractionBegunEventTag = KzTags::Interaction::Begun;
	InteractionEndedEventTag = KzTags::Interaction::Ended;

	FilterRequirement.AddContextProperty<AActor*>(TEXT("Instigator"));
	FilterRequirement.AddContextProperty<UKzInteractorComponent*>(TEXT("Interactor"));
	FilterRequirement.AddContextProperty<UKzInteractableComponent*>(TEXT("Interactable"));
}

void UKzInteractorComponent::BeginPlay()
{
	Super::BeginPlay();

	// The end of our interaction comes from the subsystem, never from whoever caused it
	if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
	{
		Subsystem->OnInteractionEnded.AddDynamic(this, &UKzInteractorComponent::HandleInteractionEnded);
	}

	StartScanning();
}

void UKzInteractorComponent::StartScanning()
{
	// Only scan on the local client (or the server if this is an AI).
	if (GetOwner()->GetLocalRole() != ROLE_SimulatedProxy)
	{
		if (!GetWorld()->GetTimerManager().IsTimerActive(ScanTimerHandle))
		{
			GetWorld()->GetTimerManager().SetTimer(ScanTimerHandle, this, &UKzInteractorComponent::PerformScan, ScanRate, true);
		}
	}
}

void UKzInteractorComponent::StopScanning()
{
	if (GetOwner()->GetLocalRole() != ROLE_SimulatedProxy)
	{
		// We use ClearTimer instead of PauseTimer so that when we resume, it evaluates immediately on the first tick
		GetWorld()->GetTimerManager().ClearTimer(ScanTimerHandle);

		// Clear current focus visually so the UI prompt disappears while we are busy
		if (UKzInteractableComponent* OldInteractable = CurrentFocus.Get())
		{
			OldInteractable->OnEndFocus.Broadcast(this);
			CurrentFocus.Reset();
			OnCurrentInteractableChanged.Broadcast(nullptr, OldInteractable);
		}
		ClearNearby();
	}
}

void UKzInteractorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
	{
		Subsystem->OnInteractionEnded.RemoveDynamic(this, &UKzInteractorComponent::HandleInteractionEnded);

		// Otherwise whatever we were holding waits for an avatar that no longer exists
		if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
		{
			Subsystem->EndInteractionsFor(this, EKzInteractionEndReason::InstigatorLost);
		}
	}

	GetWorld()->GetTimerManager().ClearTimer(ScanTimerHandle);
	ClearNearby();
	Super::EndPlay(EndPlayReason);
}

void UKzInteractorComponent::PerformScan()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UKzInteractorComponent::PerformScan);

	UKzInteractionSubsystem* Subsystem = GetWorld()->GetSubsystem<UKzInteractionSubsystem>();
	if (!Subsystem) return;

#if WITH_GAMEPLAY_DEBUGGER
	LastDebugCandidates.Empty();
#endif

	// Query the grid (broad and narrow phase are done internally)
	FTransform WorldTransform = GetComponentTransform();
	TArray<UKzInteractableComponent*> Candidates = Subsystem->QueryInteractables(Shape, WorldTransform.GetLocation(), WorldTransform.GetRotation());
	KeepInRange(Candidates, FocusInRange, &FInteractionGridSemantics::GetShape, *Subsystem, WorldTransform);

	UKzInteractableComponent* BestCandidate = nullptr;
	float BestScore = -1.0f;

	for (UKzInteractableComponent* Candidate : Candidates)
	{
#if WITH_GAMEPLAY_DEBUGGER
		FKzInteractionDebugCandidate DebugInfo;
		DebugInfo.Interactable = Candidate;
		DebugInfo.Score = 0.0f;
		DebugInfo.bPassedFilters = false;
		DebugInfo.bIsBest = false;
#endif

		if (!IsFacing(*Candidate) || !PassesFilters(Candidate))
		{
#if WITH_GAMEPLAY_DEBUGGER
			LastDebugCandidates.Add(DebugInfo); // Saved as Failed
#endif
			continue;
		}

		const float Score = ScoreCandidate(Candidate);

#if WITH_GAMEPLAY_DEBUGGER
		DebugInfo.bPassedFilters = true;
		DebugInfo.Score = Score;
		LastDebugCandidates.Add(DebugInfo);
#endif

		if (Score > BestScore)
		{
			BestScore = Score;
			BestCandidate = Candidate;
		}
	}

#if WITH_GAMEPLAY_DEBUGGER
	if (BestCandidate)
	{
		for (FKzInteractionDebugCandidate& Dbg : LastDebugCandidates)
		{
			if (Dbg.Interactable == BestCandidate)
			{
				Dbg.bIsBest = true;
				break;
			}
		}
	}
#endif

	UKzInteractableComponent* OldInteractable = CurrentFocus.Get();

	if (OldInteractable != BestCandidate)
	{
		if (OldInteractable)
		{
			OldInteractable->OnEndFocus.Broadcast(this);
		}

		if (BestCandidate)
		{
			BestCandidate->OnBeginFocus.Broadcast(this);
		}

		CurrentFocus = BestCandidate;
		OnCurrentInteractableChanged.Broadcast(BestCandidate, OldInteractable);

		// Not through Interact, which is the player's press: a blocked automatic one would report a blocked press every scan
		if (BestCandidate && BestCandidate->bIsAutomaticInteraction && !BestCandidate->bTriggerRepeatedly)
		{
			InteractWith(CurrentFocus.Get());
		}
	}
	else if (BestCandidate && BestCandidate->bIsAutomaticInteraction && BestCandidate->bTriggerRepeatedly)
	{
		InteractWith(CurrentFocus.Get());
	}

	// Polled every scan rather than only on focus change: what blocks an interaction can appear or clear
	// while the player stands still, and the prompt has to follow
	UpdateFocusAvailability();

	UpdateNearby(*Subsystem, WorldTransform);
}

void UKzInteractorComponent::KeepInRange(TArray<UKzInteractableComponent*>& Found, TSet<TWeakObjectPtr<UKzInteractableComponent>>& InRange,
	TFunctionRef<FKzShapeInstance(const UKzInteractableComponent*)> CandidateShape, const UKzInteractionSubsystem& Subsystem,
	const FTransform& WorldTransform) const
{
	// Coming in took a real overlap, which the grid tested; what was in already needs only one test of its own, against its grown shape
	if (Hysteresis > 0.0f)
	{
		for (const TWeakObjectPtr<UKzInteractableComponent>& Was : InRange)
		{
			UKzInteractableComponent* Candidate = Was.Get();
			if (Candidate && !Found.Contains(Candidate) && Subsystem.GetAllRegisteredInteractables().Contains(Candidate)
				&& Kz::GJK::Intersect(Shape, WorldTransform.GetLocation(), WorldTransform.GetRotation(),
					CandidateShape(Candidate) + Hysteresis, Candidate->GetComponentLocation(), Candidate->GetComponentQuat()))
			{
				Found.Add(Candidate);
			}
		}
	}

	InRange.Reset();
	for (UKzInteractableComponent* Candidate : Found)
	{
		InRange.Add(Candidate);
	}
}

float UKzInteractorComponent::ScoreCandidate(UKzInteractableComponent* Candidate)
{
	// A spot on the nearest side can lie behind whoever already stands at it, so that one is scored by the interactable itself
	const bool bFixedSpot = Candidate->bRequiresInteractionSpot && Candidate->SpotMode == EKzInteractionSpotMode::Fixed;
	const FKzTransformSource CandidateTransformSource = bFixedSpot ? Candidate->InteractionSpot.ToTransformSource(Candidate) : FKzTransformSource(Candidate);
	return UKzTargetScoringLibrary::EvaluateTarget(FKzTransformSource(this), CandidateTransformSource, ScoringProfile);
}

bool UKzInteractorComponent::PassesFilters(UKzInteractableComponent* Candidate)
{
	FilterRequirement.SetContextProperty(TEXT("Instigator"), GetOwner());
	FilterRequirement.SetContextProperty(TEXT("Interactor"), this);
	FilterRequirement.SetContextProperty(TEXT("Interactable"), Candidate);
	return FScriptableRequirement::EvaluateRequirement(this, FilterRequirement) && Candidate->CanInteract(this);
}

bool UKzInteractorComponent::IsFacing(const UKzInteractableComponent& Candidate) const
{
	// Degrees more on each side for what is already focused, so turning on the edge doesn't flicker it
	constexpr float FocusedMargin = 10.0f;

	float Angle = Candidate.bOverrideFacingAngle ? Candidate.FacingAngle : FacingAngle;
	if (CurrentFocus.Get() == &Candidate)
	{
		Angle += FocusedMargin * 2.0f;
	}

	const AActor* OwnerActor = GetOwner();
	if (Angle >= 360.0f || Candidate.bIsAutomaticInteraction || !OwnerActor)
	{
		return true;
	}

	// Standing on it, there is no telling which way it lies
	const FVector Way = Candidate.GetComponentLocation() - OwnerActor->GetActorLocation();
	return Way.SizeSquared2D() <= FMath::Square(OwnerActor->GetSimpleCollisionRadius())
		|| FKzMath::GetHorizontalAngle(OwnerActor->GetActorForwardVector(), Way) <= Angle * 0.5f;
}

void UKzInteractorComponent::UpdateNearby(const UKzInteractionSubsystem& Subsystem, const FTransform& WorldTransform)
{
	TArray<UKzInteractableComponent*> Found = Subsystem.QueryNearbyInteractables(Shape, WorldTransform.GetLocation(), WorldTransform.GetRotation());
	KeepInRange(Found, NearbyInRange, &FInteractionNearbyGridSemantics::GetShape, Subsystem, WorldTransform);

	TSet<TWeakObjectPtr<UKzInteractableComponent>> NowNearby;
	UKzInteractableComponent* BestNearby = nullptr;
	float BestScore = -1.0f;
	for (UKzInteractableComponent* Candidate : Found)
	{
		if (PassesFilters(Candidate))
		{
			NowNearby.Add(Candidate);

			// Scored only while nothing is focused, the only time it is shown, and only if it has something to show
			if (!CurrentFocus.IsValid() && Candidate->ShowsNearbyPrompt())
			{
				const float Score = ScoreCandidate(Candidate);
				if (Score > BestScore)
				{
					BestScore = Score;
					BestNearby = Candidate;
				}
			}
		}
	}
	NearbyFocus = BestNearby;

	// Like the focus, only the one a prompt shows is evaluated
	NearbyFocusUnavailableReason = FGameplayTag();
	if (BestNearby)
	{
		BestNearby->GetAvailability(this, NearbyFocusUnavailableReason);
	}

	// Swapped before telling anyone: a listener may stop the scan, which clears the set
	const TSet<TWeakObjectPtr<UKzInteractableComponent>> Previous = MoveTemp(NearbyInteractables);
	NearbyInteractables = NowNearby;
	for (const TWeakObjectPtr<UKzInteractableComponent>& Left : Previous)
	{
		if (Left.IsValid() && !NowNearby.Contains(Left))
		{
			Left->OnEndNearby.Broadcast(this);
		}
	}
	for (const TWeakObjectPtr<UKzInteractableComponent>& Came : NowNearby)
	{
		if (Came.IsValid() && !Previous.Contains(Came))
		{
			Came->OnBeginNearby.Broadcast(this);
		}
	}
}

void UKzInteractorComponent::ClearNearby()
{
	// Leaving the scan forgets what was in range too: when it resumes, coming in takes a real overlap again
	FocusInRange.Reset();
	NearbyInRange.Reset();
	NearbyFocus.Reset();
	NearbyFocusUnavailableReason = FGameplayTag();

	const TSet<TWeakObjectPtr<UKzInteractableComponent>> Previous = MoveTemp(NearbyInteractables);
	NearbyInteractables.Reset();
	for (const TWeakObjectPtr<UKzInteractableComponent>& Left : Previous)
	{
		if (Left.IsValid())
		{
			Left->OnEndNearby.Broadcast(this);
		}
	}
}

TArray<UKzInteractableComponent*> UKzInteractorComponent::GetNearbyInteractables() const
{
	TArray<UKzInteractableComponent*> Nearby;
	for (const TWeakObjectPtr<UKzInteractableComponent>& Each : NearbyInteractables)
	{
		if (Each.IsValid())
		{
			Nearby.Add(Each.Get());
		}
	}
	return Nearby;
}

void UKzInteractorComponent::UpdateFocusAvailability()
{
	UKzInteractableComponent* Focus = CurrentFocus.Get();

	bool bAvailable = true;
	FGameplayTag Reason;

	if (Focus)
	{
		bAvailable = Focus->GetAvailability(this, Reason);
	}

	// Only the focus is polled, so this costs one evaluation per scan no matter how crowded the room is
	if (bAvailable == bFocusAvailable && Reason == FocusUnavailableReason)
	{
		return;
	}

	bFocusAvailable = bAvailable;
	FocusUnavailableReason = Reason;

	OnFocusAvailabilityChanged.Broadcast(Focus, bAvailable, Reason);
}

EKzInteractionResult UKzInteractorComponent::Interact()
{
	UKzInteractableComponent* Focus = CurrentFocus.Get();

	// Decided on what the player sees, which also spares a client asking for what would be refused
	if (Focus && !bFocusAvailable)
	{
		const FGameplayTag Reason = FocusUnavailableReason;
		OnInteractBlocked.Broadcast(Focus, Reason);
		Focus->OnInteractBlocked.Broadcast(this, Reason);
		return EKzInteractionResult::Ignored;
	}

	return InteractWith(Focus);
}

EKzInteractionResult UKzInteractorComponent::InteractWith(UKzInteractableComponent* Target)
{
	UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	if (!Target || !Subsystem)
	{
		return EKzInteractionResult::Ignored;
	}

	if (!HasInteractionAuthority())
	{
		// Ask and wait: a wrong guess is worse than a late answer for something the player gets locked into
		ServerInteractWith(Target);
		return EKzInteractionResult::Pending;
	}

	FKzInteractionHandle Handle;
	const EKzInteractionResult Result = Subsystem->BeginInteraction(this, Target, Handle);

	// CurrentInteraction and scanning are already handled by HandleInteractionBegun
	if (Handle.IsValid())
	{
		UpdateReplicatedInteraction(Target, EKzInteractionEndReason::Released);
	}

	return Result;
}

void UKzInteractorComponent::ServerInteractWith_Implementation(UKzInteractableComponent* Target)
{
	// Runs the authoritative path, which validates it like any other request
	InteractWith(Target);
}

void UKzInteractorComponent::ServerEndInteraction_Implementation(EKzInteractionEndReason Reason)
{
	EndCurrentInteraction(Reason);
}

void UKzInteractorComponent::PauseScanning()
{
	// Stops the timer but leaves 'Focus' intact so the UI prompt remains on screen
	GetWorld()->GetTimerManager().ClearTimer(ScanTimerHandle);
}

void UKzInteractorComponent::ResumeScanning()
{
	StartScanning();
}

void UKzInteractorComponent::StopCurrentInteraction()
{
	EndCurrentInteraction(EKzInteractionEndReason::Released);
}

void UKzInteractorComponent::EndCurrentInteraction(EKzInteractionEndReason Reason)
{
	if (!HasInteractionAuthority())
	{
		ServerEndInteraction(Reason);
		return;
	}

	if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
	{
		// The rest happens in HandleInteractionEnded, which also runs when somebody else ends it
		Subsystem->EndInteraction(CurrentInteraction, Reason);
	}
}

UKzInteractableComponent* UKzInteractorComponent::GetActiveInteractable() const
{
	const UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	const FKzInteraction* Interaction = Subsystem ? Subsystem->FindInteraction(CurrentInteraction) : nullptr;

	return Interaction ? Interaction->Interactable.Get() : nullptr;
}

bool UKzInteractorComponent::HasInteractionAuthority() const
{
	const UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	return Subsystem ? Subsystem->HasInteractionAuthority() : true;
}

void UKzInteractorComponent::UpdateReplicatedInteraction(UKzInteractableComponent* Interactable, EKzInteractionEndReason Reason, FGameplayTag Detail)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	ReplicatedInteraction.Interactable = Interactable;
	ReplicatedInteraction.LastEndReason = Reason;
	ReplicatedInteraction.LastEndDetail = Detail;
	ReplicatedInteraction.Sequence++;
}

void UKzInteractorComponent::MirrorServerInteraction(UKzInteractableComponent* Target)
{
	UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	if (!Subsystem || !Target)
	{
		return;
	}

	FKzInteractionHandle Handle;
	Subsystem->BeginInteraction(this, Target, Handle);
}

void UKzInteractorComponent::OnRep_ReplicatedInteraction(const FKzReplicatedInteraction& OldValue)
{
	UKzInteractableComponent* ServerTarget = ReplicatedInteraction.Interactable;
	UKzInteractableComponent* LocalTarget = GetActiveInteractable();

	// A new sequence on the same target means the old interaction ended and another began
	const bool bSameInteraction = LocalTarget == ServerTarget && OldValue.Sequence == ReplicatedInteraction.Sequence;
	if (bSameInteraction)
	{
		return;
	}

	if (LocalTarget)
	{
		if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
		{
			Subsystem->EndInteraction(CurrentInteraction, ReplicatedInteraction.LastEndReason, ReplicatedInteraction.LastEndDetail);
		}
	}

	if (ServerTarget)
	{
		MirrorServerInteraction(ServerTarget);
	}
}

void UKzInteractorComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Simulated proxies need it too, to play the cosmetic side of somebody else's interaction
	DOREPLIFETIME(UKzInteractorComponent, ReplicatedInteraction);
}

void UKzInteractorComponent::HandleInteractionBegun(const FKzInteraction& Interaction)
{
	// Learned here rather than from BeginInteraction's return value: this runs while that call is still
	// on the stack, and whoever reacts below must already see us as engaged
	CurrentInteraction = Interaction.Handle;

	// Fully stop scanning and clear UI focus since we are now locked in
	StopScanning();

	if (!InteractionBegunEventTag.IsValid())
	{
		return;
	}

	FGameplayEventData Payload;
	Payload.Instigator = GetOwner();
	Payload.Target = Interaction.Target.Get();
	Payload.EventTag = InteractionBegunEventTag;
	Payload.OptionalObject = Interaction.Interactable.Get();

	UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(GetOwner(), InteractionBegunEventTag, Payload);
}

void UKzInteractorComponent::HandleInteractionEnded(const FKzInteraction& Interaction, EKzInteractionEndReason Reason)
{
	if (Interaction.Handle != CurrentInteraction)
	{
		return;
	}

	CurrentInteraction.Invalidate();

	// Back to looking around, whatever ended it
	StartScanning();

	UpdateReplicatedInteraction(nullptr, Reason, Interaction.EndDetail);

	OnInteractionEnded.Broadcast(Interaction.Interactable.Get(), Reason, Interaction.EndDetail);

	if (InteractionEndedEventTag.IsValid())
	{
		FGameplayEventData Payload;
		Payload.Instigator = GetOwner();
		Payload.Target = Interaction.Target.Get();
		Payload.EventTag = InteractionEndedEventTag;

		// The detail rides as a target tag: why the target let go
		if (Interaction.EndDetail.IsValid())
		{
			Payload.TargetTags.AddTag(Interaction.EndDetail);
		}

		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(GetOwner(), InteractionEndedEventTag, Payload);
	}
}
