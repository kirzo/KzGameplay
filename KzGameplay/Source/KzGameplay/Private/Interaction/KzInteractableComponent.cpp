// Copyright 2026 kirzo

#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractorComponent.h"
#include "Interaction/KzInteractionSubsystem.h"
#include "Interaction/KzInteractableInterface.h"
#include "Interaction/KzInteractableGroupComponent.h"
#include "ScriptableTasks/ScriptableActionRunner.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/KzMath.h"

namespace
{
	using FActionKey = TPair<TWeakObjectPtr<UKzInteractorComponent>, FGameplayTag>;

	/** Where the interaction physically happens: the interaction spot, or the interactable itself when it requires none. */
	FKzTransformSource GetSpot(const UKzInteractorComponent* Interactor, const UKzInteractableComponent* Interactable)
	{
		FKzTransformSource Spot;
		if (Interactable && !Interactable->GetInteractionSpot(Spot, Interactor ? Interactor->GetOwner() : nullptr))
		{
			Spot = FKzTransformSource(Interactable);
		}
		return Spot;
	}
}

void KzInteraction::DeclareContext(FScriptableContainer& Container)
{
	Container.AddContextProperty<AActor*>(TEXT("Instigator"));
	Container.AddContextProperty<UKzInteractorComponent*>(TEXT("Interactor"));
	Container.AddContextProperty<AActor*>(TEXT("Owner"));
	Container.AddContextProperty<UKzInteractableComponent*>(TEXT("Interactable"));
	Container.AddContextProperty<FKzTransformSource>(TEXT("Spot"));
}

void KzInteraction::FillContext(FScriptableContainer& Container, UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable)
{
	Container.SetContextProperty(TEXT("Instigator"), Interactor ? Interactor->GetOwner() : nullptr);
	Container.SetContextProperty(TEXT("Interactor"), Interactor);
	Container.SetContextProperty(TEXT("Owner"), Interactable ? Interactable->GetOwner() : nullptr);
	Container.SetContextProperty(TEXT("Interactable"), Interactable);
	Container.SetContextProperty(TEXT("Spot"), GetSpot(Interactor, Interactable));
}

FScriptableContext KzInteraction::MakeContext(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable)
{
	FScriptableContext Context;
	Context.SetProperty(TEXT("Instigator"), Interactor ? Interactor->GetOwner() : nullptr);
	Context.SetProperty(TEXT("Interactor"), Interactor);
	Context.SetProperty(TEXT("Owner"), Interactable ? Interactable->GetOwner() : nullptr);
	Context.SetProperty(TEXT("Interactable"), Interactable);
	Context.SetProperty(TEXT("Spot"), GetSpot(Interactor, Interactable));
	return Context;
}

void KzInteraction::DeclareEndContext(FScriptableContainer& Container)
{
	DeclareContext(Container);
	Container.AddContextProperty<EKzInteractionEndReason>(TEXT("Reason"));
	Container.AddContextProperty<FGameplayTag>(TEXT("Detail"));
}

FScriptableContext KzInteraction::MakeEndContext(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, EKzInteractionEndReason Reason, FGameplayTag Detail)
{
	FScriptableContext Context = MakeContext(Interactor, Interactable);
	Context.SetProperty(TEXT("Reason"), Reason);
	Context.SetProperty(TEXT("Detail"), Detail);
	return Context;
}

namespace
{
	/** Runs a copy of Action, so several interactions can run it at once, each with its own state; null when it has nothing to run. */
	UScriptableActionRunner* RunInteractionCopy(const FScriptableAction& Action, UObject* Owner, const FScriptableContext& Context)
	{
		return Action.Tasks.IsEmpty() ? nullptr : FScriptableAction::RunCopy(Owner, Action, Context);
	}

	/** Runs a copy of Action for as long as Interaction lasts: its cleanup stops whatever the copy still runs. */
	UScriptableActionRunner* RunWhileInteraction(const FScriptableAction& Action, UObject* Owner, const FScriptableContext& Context, const FKzInteraction& Interaction)
	{
		UScriptableActionRunner* Runner = RunInteractionCopy(Action, Owner, Context);
		if (Runner)
		{
			TWeakObjectPtr<UScriptableActionRunner> WeakRunner(Runner);
			Interaction.AddCleanup([WeakRunner]
			{
				if (WeakRunner.IsValid())
				{
					WeakRunner->Cancel();
				}
			});
		}
		return Runner;
	}
}

FKzInteractionAction::FKzInteractionAction()
{
	KzInteraction::DeclareContext(Requirement);
	KzInteraction::DeclareContext(Effect);
}

FKzInteractionRule::FKzInteractionRule()
{
	KzInteraction::DeclareContext(Requirement);
}

UKzInteractableComponent::UKzInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	KzInteraction::DeclareContext(InteractionAction);
	KzInteraction::DeclareContext(WhileAction);
	KzInteraction::DeclareEndContext(EndAction);
}

const FKzInteractionRule* UKzInteractableComponent::FindFailedRule(UKzInteractorComponent* Interactor, ERuleCheck Check) const
{
	UKzInteractableComponent* MutableThis = const_cast<UKzInteractableComponent*>(this);

	auto FindIn = [Interactor, Check, MutableThis](TArray<FKzInteractionRule>& InRules) -> const FKzInteractionRule*
	{
		// In order, so the first rule that fails is the one reported
		for (FKzInteractionRule& Rule : InRules)
		{
			const bool bAsked = Check == ERuleCheck::End ? Rule.bEndIfFails : Rule.OnFail == (Check == ERuleCheck::Hide ? EKzInteractionRuleFail::Hide : EKzInteractionRuleFail::Block);
			if (!bAsked)
			{
				continue;
			}

			KzInteraction::FillContext(Rule.Requirement, Interactor, MutableThis);
			if (!FScriptableRequirement::EvaluateRequirement(Interactor, Rule.Requirement))
			{
				return &Rule;
			}
		}
		return nullptr;
	};

	if (const FKzInteractionRule* Failed = FindIn(Rules))
	{
		return Failed;
	}

	for (const TWeakObjectPtr<UKzInteractableGroupComponent>& Group : Groups)
	{
		if (UKzInteractableGroupComponent* Resolved = Group.Get())
		{
			if (const FKzInteractionRule* Failed = FindIn(Resolved->Rules))
			{
				return Failed;
			}
		}
	}

	return nullptr;
}

void UKzInteractableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Unregistering ends whatever was running on us, so nobody holds a dead target
	if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
	{
		Subsystem->UnregisterInteractable(this);
	}

	Super::EndPlay(EndPlayReason);
}

void UKzInteractableComponent::Activate(bool bReset)
{
	Super::Activate(bReset);

	// Asked about every scan and every validation, so gathered once instead of on each question
	Handlers.Reset();
	Groups.Reset();
	if (AActor* OwnerActor = GetOwner())
	{
		if (OwnerActor->Implements<UKzInteractableInterface>())
		{
			Handlers.Add(OwnerActor);
		}
		for (UActorComponent* Component : OwnerActor->GetComponentsByInterface(UKzInteractableInterface::StaticClass()))
		{
			if (Component != this)
			{
				Handlers.Add(Component);
			}
		}

		TInlineComponentArray<UKzInteractableGroupComponent*> OwnerGroups(OwnerActor);
		for (UKzInteractableGroupComponent* Group : OwnerGroups)
		{
			if (Group->IsMember(this))
			{
				Groups.Add(Group);
			}
		}
	}

	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		if (UKzInteractionSubsystem* Subsystem = GetWorld()->GetSubsystem<UKzInteractionSubsystem>())
		{
			Subsystem->RegisterInteractable(this);
		}
	}
}

void UKzInteractableComponent::Deactivate()
{
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		if (UKzInteractionSubsystem* Subsystem = GetWorld()->GetSubsystem<UKzInteractionSubsystem>())
		{
			Subsystem->UnregisterInteractable(this);
		}
	}

	Super::Deactivate();
}

bool UKzInteractableComponent::GetInteractionSpot(FKzTransformSource& OutSpot, const AActor* Instigator) const
{
	if (!bRequiresInteractionSpot)
	{
		return false;
	}

	if (SpotMode == EKzInteractionSpotMode::NearestSide)
	{
		const AActor* Owner = GetOwner();
		const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(GetAttachParent());
		if (!Body && Owner)
		{
			Body = Cast<UPrimitiveComponent>(Owner->GetRootComponent());
		}
		if (!Body || !Instigator)
		{
			OutSpot = FKzTransformSource(this);
			return true;
		}

		// Upright and turned with the body, so its sides are the ones it stands on now, also lying on one of them after a kick.
		// Its box is measured in that frame as it lies, unscaled, so distances compare as they do in the world
		const FTransform Frame = Body->GetComponentTransform();
		const FTransform Upright(FQuat(FVector::UpVector, FMath::DegreesToRadians(FKzMath::GetUprightYaw(Frame.GetRotation()))), Frame.GetLocation());
		const FQuat Tilt = Upright.GetRotation().Inverse() * Frame.GetRotation();
		const FVector Scale = Frame.GetScale3D();
		const FBoxSphereBounds Local = Body->CalcLocalBounds();
		const FVector Half = (Local.BoxExtent * Scale).GetAbs();
		const FVector Center = Tilt.RotateVector(Local.Origin * Scale);
		const FVector Extent = Tilt.RotateVector(FVector(Half.X, 0.0, 0.0)).GetAbs() + Tilt.RotateVector(FVector(0.0, Half.Y, 0.0)).GetAbs() + Tilt.RotateVector(FVector(0.0, 0.0, Half.Z)).GetAbs();
		const FVector Offset = Upright.InverseTransformPosition(Instigator->GetActorLocation()) - Center;

		// The side they are furthest out from, at the point of it nearest to them, on the floor
		const bool bAlongX = FMath::Abs(Offset.X) - Extent.X > FMath::Abs(Offset.Y) - Extent.Y;
		FVector Point(FMath::Clamp(Offset.X, -Extent.X, Extent.X), FMath::Clamp(Offset.Y, -Extent.Y, Extent.Y), -Extent.Z);
		FVector Normal = FVector::ZeroVector;
		if (bAlongX)
		{
			Normal.X = Offset.X >= 0.0 ? 1.0 : -1.0;
			Point.X = Normal.X * (Extent.X + SpotDistance);
		}
		else
		{
			Normal.Y = Offset.Y >= 0.0 ? 1.0 : -1.0;
			Point.Y = Normal.Y * (Extent.Y + SpotDistance);
		}

		// Facing the side, and given relative to the body so it moves and turns with it
		const FRotator Facing(0.0, Upright.TransformVectorNoScale(-Normal).Rotation().Yaw, 0.0);
		const FTransform Spot(Facing, Upright.TransformPosition(Center + Point));
		OutSpot = FKzTransformSource(Body, NAME_None, Spot.GetRelativeTransform(Frame));
		return true;
	}

	FTransform Resolved;
	OutSpot = InteractionSpot.GetSocketTransform(this, Resolved) ? InteractionSpot.ToTransformSource(this) : FKzTransformSource(this);
	return true;
}

bool UKzInteractableComponent::CanBeApproachedFrom(const FVector& Location) const
{
	if (!bLimitApproach)
	{
		return true;
	}

	const FVector Way = (Location - GetComponentLocation()).GetSafeNormal();
	return (GetForwardVector() | Way) >= FMath::Cos(FMath::DegreesToRadians(ApproachAngle));
}

bool UKzInteractableComponent::CanInteract(UKzInteractorComponent* Interactor) const
{
	if (!Interactor) return false;

	if (IsInteractionFull() && !HasInteractor(Interactor))
	{
		return false;
	}

	// From where its owner stands, not from where its reach is: that can lie past the very thing it reaches for
	const AActor* Instigator = Interactor->GetOwner();
	if (Instigator && !CanBeApproachedFrom(Instigator->GetActorLocation()))
	{
		return false;
	}

	if (FindFailedRule(Interactor, ERuleCheck::Hide))
	{
		return false;
	}

	UKzInteractableComponent* MutableThis = const_cast<UKzInteractableComponent*>(this);
	if (!GetOwner()) return false;

	return ForEachHandler([Interactor, MutableThis](UObject* Handler) { return IKzInteractableInterface::Execute_CanInteract(Handler, Interactor, MutableThis); });
}

bool UKzInteractableComponent::GetAvailability(UKzInteractorComponent* Interactor, FGameplayTag& OutReason) const
{
	OutReason = FGameplayTag();

	if (!Interactor)
	{
		return false;
	}

	if (const FKzInteractionRule* Failed = FindFailedRule(Interactor, ERuleCheck::Block))
	{
		OutReason = Failed->Reason;
		return false;
	}

	UKzInteractableComponent* MutableThis = const_cast<UKzInteractableComponent*>(this);
	if (!GetOwner())
	{
		return false;
	}

	return ForEachHandler([Interactor, MutableThis, &OutReason](UObject* Handler) { return IKzInteractableInterface::Execute_GetInteractionAvailability(Handler, Interactor, MutableThis, OutReason); });
}

FText UKzInteractableComponent::GetPromptText(UKzInteractorComponent* Interactor) const
{
	return FormatPrompt(PromptText, Interactor);
}

FText UKzInteractableComponent::GetNearbyPromptText(UKzInteractorComponent* Interactor) const
{
	return FormatPrompt(GetNearbyPromptSource(), Interactor);
}

FText UKzInteractableComponent::FormatPrompt(const FText& Source, UKzInteractorComponent* Interactor) const
{
	FFormatNamedArguments Arguments;
	UKzInteractableComponent* MutableThis = const_cast<UKzInteractableComponent*>(this);
	ForEachHandler([Interactor, MutableThis, &Arguments](UObject* Handler)
		{
			for (const TPair<FString, FText>& Argument : IKzInteractableInterface::Execute_GetPromptArguments(Handler, Interactor, MutableThis))
			{
				Arguments.Add(Argument.Key, Argument.Value);
			}
			return true;
		});

	return Arguments.IsEmpty() ? Source : FText::Format(FTextFormat(Source), Arguments);
}

const FKzInteractionAction* UKzInteractableComponent::FindAction(FGameplayTag InputTag) const
{
	if (!InputTag.IsValid())
	{
		return nullptr;
	}

	return Actions.FindByPredicate([InputTag](const FKzInteractionAction& Action) { return Action.InputTag == InputTag; });
}

FGameplayTagContainer UKzInteractableComponent::GetActionInputTags() const
{
	FGameplayTagContainer Tags;
	for (const FKzInteractionAction& Action : Actions)
	{
		Tags.AddTag(Action.InputTag);
	}

	return Tags;
}

bool UKzInteractableComponent::GetAction(FGameplayTag InputTag, FKzInteractionAction& OutAction) const
{
	if (const FKzInteractionAction* Action = FindAction(InputTag))
	{
		OutAction = *Action;
		return true;
	}

	return false;
}

bool UKzInteractableComponent::CanRunAction(FGameplayTag InputTag, UKzInteractorComponent* Interactor) const
{
	const FKzInteractionAction* Action = FindAction(InputTag);
	if (!Action || !Interactor)
	{
		return false;
	}

	if (Action->Cooldown > 0.0f)
	{
		const double* LastUse = LastActionTimes.Find(FActionKey(Interactor, InputTag));
		const UWorld* World = GetWorld();

		if (LastUse && World && World->GetTimeSeconds() - *LastUse < Action->Cooldown)
		{
			return false;
		}
	}

	UKzInteractableComponent* MutableThis = const_cast<UKzInteractableComponent*>(this);

	KzInteraction::FillContext(Action->Requirement, Interactor, MutableThis);

	return FScriptableRequirement::EvaluateRequirement(Interactor, Action->Requirement);
}

bool UKzInteractableComponent::RunAction(FGameplayTag InputTag, UKzInteractorComponent* Interactor)
{
	// Re-checked here because the animation put time between the press and this call
	if (!CanRunAction(InputTag, Interactor))
	{
		return false;
	}

	FKzInteractionAction* Action = Actions.FindByPredicate([InputTag](const FKzInteractionAction& Candidate) { return Candidate.InputTag == InputTag; });
	if (!Action)
	{
		return false;
	}

	if (const UWorld* World = GetWorld())
	{
		// Instigators that are gone leave their times behind
		for (auto It = LastActionTimes.CreateIterator(); It; ++It)
		{
			if (!It.Key().Key.IsValid())
			{
				It.RemoveCurrent();
			}
		}
		LastActionTimes.Add(FActionKey(Interactor, InputTag), World->GetTimeSeconds());
	}

	KzInteraction::FillContext(Action->Effect, Interactor, this);
	Action->Effect.Run(this);

	// Then the handlers, for whatever the action means in code rather than in data
	ForEachHandler([this, Interactor, InputTag](UObject* Handler)
	{
		IKzInteractableInterface::Execute_OnInteractionAction(Handler, Interactor, this, InputTag);
		return true;
	});

	return true;
}

void UKzInteractableComponent::PressPerformedAction(FGameplayTag InputTag, UKzInteractorComponent* Interactor)
{
	if (!PerformedAction.IsValid())
	{
		StartPerformedAction(InputTag, Interactor);
	}
	else if (bPerformedActionLanded)
	{
		KeptPress = InputTag;
		KeptPressInteractor = Interactor;
	}
}

void UKzInteractableComponent::StartPerformedAction(FGameplayTag InputTag, UKzInteractorComponent* Interactor)
{
	if (!CanRunAction(InputTag, Interactor))
	{
		return;
	}

	PerformedAction = InputTag;
	PerformingInteractor = Interactor;
	bPerformedActionLanded = false;
	ForEachHandler([this, Interactor, InputTag](UObject* Handler)
	{
		IKzInteractableInterface::Execute_OnPerformedActionStarted(Handler, Interactor, this, InputTag);
		return true;
	});
	OnActionStarted.Broadcast(Interactor, InputTag);
}

void UKzInteractableComponent::LandAction()
{
	if (!PerformedAction.IsValid() || bPerformedActionLanded)
	{
		return;
	}

	bPerformedActionLanded = true;
	RunAction(PerformedAction, PerformingInteractor.Get());
}

void UKzInteractableComponent::FinishAction()
{
	if (!PerformedAction.IsValid())
	{
		return;
	}

	const FGameplayTag Next = KeptPress;
	UKzInteractorComponent* Interactor = KeptPressInteractor.Get();
	PerformedAction = FGameplayTag();
	PerformingInteractor.Reset();
	bPerformedActionLanded = false;
	KeptPress = FGameplayTag();
	KeptPressInteractor.Reset();

	// A press kept while it ran starts the next one right away, as long as whoever made it still interacts
	if (Next.IsValid() && Interactor && HasInteractor(Interactor))
	{
		StartPerformedAction(Next, Interactor);
	}
}

bool UKzInteractableComponent::ForEachHandler(TFunctionRef<bool(UObject*)> Visit) const
{
	for (const TWeakObjectPtr<UObject>& Handler : Handlers)
	{
		UObject* Object = Handler.Get();
		if (Object && !Visit(Object))
		{
			return false;
		}
	}
	return true;
}

int32 UKzInteractableComponent::GetInteractionCount() const
{
	const UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	return Subsystem ? Subsystem->CountInteractionsOn(this) : 0;
}

bool UKzInteractableComponent::IsInteractionFull() const
{
	if (MaxInteractors <= 0) return false; // 0 or less means unlimited

	return GetInteractionCount() >= MaxInteractors;
}

bool UKzInteractableComponent::HasInteractor(const UKzInteractorComponent* Interactor) const
{
	const UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	if (!Subsystem || !Interactor)
	{
		return false;
	}

	const FKzInteractionHandle Handle = Subsystem->FindInteractionFor(Interactor);
	const FKzInteraction* Interaction = Subsystem->FindInteraction(Handle);

	return Interaction && Interaction->Interactable.Get() == this;
}

bool UKzInteractableComponent::IsActorInteracting(const AActor* Actor) const
{
	const UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	return Subsystem && Subsystem->IsActorInteractingWith(Actor, this);
}

EKzInteractionResult UKzInteractableComponent::EvaluateInteractionResult(UKzInteractorComponent* Interactor)
{
	if (!Interactor) return EKzInteractionResult::Ignored;

	// Continuous > Completed > Ignored: a handler can raise the answer, never lower it
	EKzInteractionResult FinalResult = bEndWithInteractionAction ? EKzInteractionResult::Continuous : DefaultInteractionResult;
	ForEachHandler([this, Interactor, &FinalResult](UObject* Handler)
	{
		const EKzInteractionResult Result = IKzInteractableInterface::Execute_GetInteractionResult(Handler, Interactor, this);
		if (Result == EKzInteractionResult::Continuous) FinalResult = EKzInteractionResult::Continuous;
		else if (Result == EKzInteractionResult::Completed && FinalResult == EKzInteractionResult::Ignored) FinalResult = EKzInteractionResult::Completed;
		return true;
	});

	return FinalResult;
}

void UKzInteractableComponent::NotifyInteractionBegun(UKzInteractorComponent* Interactor, const FKzInteraction& Interaction)
{
	if (!Interactor) return;

	ForEachHandler([this, Interactor, &Interaction](UObject* Handler)
	{
		IKzInteractableInterface::Execute_OnInteractionBegun(Handler, Interactor, this, Interaction);
		return true;
	});

	OnInteract.Broadcast(Interactor);

	if (!bEndWithInteractionAction)
	{
		KzInteraction::FillContext(InteractionAction, Interactor, this);
		InteractionAction.Run(this);
	}

	// Ours first, then our groups': copies, since a group's are shared by all its members
	const FScriptableContext Context = KzInteraction::MakeContext(Interactor, this);
	RunWhileInteraction(WhileAction, this, Context, Interaction);
	for (const TWeakObjectPtr<UKzInteractableGroupComponent>& Group : Groups)
	{
		if (UKzInteractableGroupComponent* Resolved = Group.Get())
		{
			RunInteractionCopy(Resolved->InteractionAction, Resolved, Context);
			RunWhileInteraction(Resolved->WhileAction, Resolved, Context, Interaction);
		}
	}

	// Last, so an action that ends at once ends an interaction whose while actions are already running
	if (bEndWithInteractionAction)
	{
		UScriptableActionRunner* Runner = RunWhileInteraction(InteractionAction, this, Context, Interaction);
		UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
		if (Subsystem && Subsystem->HasInteractionAuthority())
		{
			// Ending it first stops the action, which finishes it, and ending twice does nothing
			const FKzInteractionHandle Handle = Interaction.Handle;
			if (Runner && Runner->IsRunning())
			{
				Runner->OnFinishedNative.AddWeakLambda(Subsystem, [Subsystem, Handle] { Subsystem->EndInteraction(Handle, EKzInteractionEndReason::Completed); });
			}
			else
			{
				Subsystem->EndInteraction(Handle, EKzInteractionEndReason::Completed);
			}
		}
	}
}

void UKzInteractableComponent::NotifyInteractionEnded(const FKzInteraction& Interaction, EKzInteractionEndReason Reason)
{
	// An action whose instigator leaves halfway lands nothing more, but still finishes, so a press kept from somebody else starts the next
	if (PerformedAction.IsValid() && PerformingInteractor == Interaction.Interactor)
	{
		PerformingInteractor.Reset();
		bPerformedActionLanded = true;
	}
	if (KeptPress.IsValid() && KeptPressInteractor == Interaction.Interactor)
	{
		KeptPress = FGameplayTag();
		KeptPressInteractor.Reset();
	}

	if (!GetOwner())
	{
		return;
	}

	ForEachHandler([&Interaction, Reason](UObject* Handler)
	{
		IKzInteractableInterface::Execute_OnInteractionEnded(Handler, Interaction, Reason);
		return true;
	});

	OnInteractionEnded.Broadcast(Interaction.Interactor.Get(), Reason, Interaction.EndDetail);

	// After the cleanup, so the while actions have already stopped
	const FScriptableContext Context = KzInteraction::MakeEndContext(Interaction.Interactor.Get(), this, Reason, Interaction.EndDetail);
	RunInteractionCopy(EndAction, this, Context);
	for (const TWeakObjectPtr<UKzInteractableGroupComponent>& Group : Groups)
	{
		if (UKzInteractableGroupComponent* Resolved = Group.Get())
		{
			RunInteractionCopy(Resolved->EndAction, Resolved, Context);
		}
	}
}

bool UKzInteractableComponent::ShouldKeepInteractionAlive(const FKzInteraction& Interaction, EKzInteractionEndReason& OutReason, FGameplayTag& OutDetail) const
{
	// Range first, since it is the one rule every continuous interaction shares
	if (KeepAliveRange > 0.0f)
	{
		const AActor* Holder = Interaction.Instigator.Get();
		if (!Holder || FVector::Dist(Holder->GetActorLocation(), GetComponentLocation()) > KeepAliveRange)
		{
			OutReason = EKzInteractionEndReason::OutOfRange;
			return false;
		}
	}

	if (!GetOwner())
	{
		OutReason = EKzInteractionEndReason::TargetLost;
		return false;
	}

	// The rules that describe the object, asked again for as long as it runs
	UKzInteractorComponent* Interactor = Interaction.Interactor.Get();
	if (const FKzInteractionRule* Failed = Interactor ? FindFailedRule(Interactor, ERuleCheck::End) : nullptr)
	{
		OutReason = EKzInteractionEndReason::ConditionFailed;
		OutDetail = Failed->Reason;
		return false;
	}

	return ForEachHandler([&Interaction, &OutReason](UObject* Handler) { return IKzInteractableInterface::Execute_ShouldKeepInteractionAlive(Handler, Interaction, OutReason); });
}

void UKzInteractableComponent::StopAllInteractions(EKzInteractionEndReason Reason)
{
	if (UKzInteractionSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr)
	{
		Subsystem->EndInteractionsOn(this, Reason);
	}
}