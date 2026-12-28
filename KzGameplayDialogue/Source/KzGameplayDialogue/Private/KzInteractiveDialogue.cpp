// Copyright 2026 kirzo

#include "KzInteractiveDialogue.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Interaction/KzInteractionAction.h"
#include "Interaction/KzInteractorComponent.h"
#include "KzDialoguePlayer.h"
#include "KzDialogueSubsystem.h"
#include "Math/Geometry/Shapes/KzSphere.h"
#include "Math/KzMath.h"
#include "Save/KzSaveComponent.h"
#include "ScriptableContext.h"
#include "ScriptableTasks/ScriptableActionRunner.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "Sensors/KzSensorComponent.h"

#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Graph/KzDialogueGraph.h"
#include "Graph/KzDialogueGraphNodes.h"
#include "LevelSequence.h"
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#endif

#define LOCTEXT_NAMESPACE "KzInteractiveDialogue"

namespace
{
	/** Seconds between looks at what can end a dialogue that plays. */
	constexpr float WatchInterval = 0.1f;

	/** Seconds between tries while the player waits inside. */
	constexpr float EnterInterval = 0.25f;

	/** Seconds before one with Stay tries again after being refused. */
	constexpr float RejectedInterval = 1.0f;

	const FName CompletedContext(TEXT("Completed"));
	const FName ResultContext(TEXT("Result"));
	const FName FirstTimeContext(TEXT("FirstTime"));
	const FName ExitContext(TEXT("Exit"));

#if WITH_EDITOR
	/** Whether a node of the graph, or of its sub graphs, plays the sequence. */
	bool GraphPlaysSequence(const UKzDialogueGraph* Graph, const UMovieSceneSequence& Sequence, TSet<const UKzDialogueGraph*>& Visited)
	{
		bool bVisited = false;
		Visited.Add(Graph, &bVisited);
		if (!Graph || bVisited)
		{
			return false;
		}

		const FKzGraphData& Data = Graph->GetData();
		for (int32 Index = 0; Index < Data.NumNodes(); ++Index)
		{
			if (const FKzDialogueGraphNode_Sequence* Shot = Data.GetNode<FKzDialogueGraphNode_Sequence>(Index))
			{
				if (Shot->Sequence.Get() == &Sequence)
				{
					return true;
				}
			}
			else if (const FKzDialogueGraphNode_SubGraph* SubGraph = Data.GetNode<FKzDialogueGraphNode_SubGraph>(Index))
			{
				if (GraphPlaysSequence(SubGraph->Graph, Sequence, Visited))
				{
					return true;
				}
			}
		}
		return false;
	}
#endif
}

FKzInteractiveDialogueEntry::FKzInteractiveDialogueEntry()
{
	KzInteraction::DeclareContext(When);
}

AKzInteractiveDialogue::AKzInteractiveDialogue()
{
	PrimaryActorTick.bCanEverTick = false;

	Shape = FKzShapeInstance::Make<FKzSphere>(150.0f);
	Contents.AddDefaulted();

	Interactable = CreateDefaultSubobject<UKzInteractableComponent>(TEXT("Interactable"));
	Interactable->Shape = Shape;
	Interactable->bAutoActivate = false;
	RootComponent = Interactable;

	// The same shape as the interactable, which is the one drawn
	Sensor = CreateDefaultSubobject<UKzSensorComponent>(TEXT("Sensor"));
	Sensor->SetupAttachment(Interactable);
	Sensor->Shape = Shape;
	Sensor->ScanInterval = 0.25f;
	Sensor->bAutoActivate = false;
	Sensor->SetVisibility(false);

	SaveComponent = CreateDefaultSubobject<UKzSaveComponent>(TEXT("SaveComponent"));

	KzInteraction::DeclareContext(AvailableWhen);
	KzInteraction::DeclareContext(StartAction);
	KzInteraction::DeclareContext(EndAction);
	EndAction.AddContextProperty<bool>(CompletedContext);
	EndAction.AddContextProperty<EKzInteractiveDialogueEnd>(ResultContext);
	EndAction.AddContextProperty<bool>(FirstTimeContext);
	EndAction.AddContextProperty<FName>(ExitContext);

	SetCanBeDamaged(false);
	bReplicates = false;

#if WITH_EDITORONLY_DATA
	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/KzGameplayDialogue/EditorResources/InteractiveDialogue"));
		SpriteComponent->Sprite = SpriteTexture.Get();
		SpriteComponent->bIsScreenSizeScaled = true;
		SpriteComponent->SpriteInfo.Category = TEXT("Dialogues");
		SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("KzSpriteCategory", "Dialogues", "Dialogues");
		SpriteComponent->SetupAttachment(Interactable);
	}

	FrontArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("FrontArrow"));
	if (FrontArrow)
	{
		FrontArrow->bIsScreenSizeScaled = true;
		FrontArrow->SetupAttachment(Interactable);
		FrontArrow->SetVisibility(false);
	}
#endif
}

void AKzInteractiveDialogue::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	Interactable->Shape = Shape;
	Interactable->UpdateBounds();
	Interactable->MarkRenderStateDirty();

#if WITH_EDITORONLY_DATA
	const bool bInteracts = StartsOn == EKzInteractiveDialogueStart::Interact;
	if (SpriteComponent)
	{
		SpriteComponent->SetRelativeLocation(bInteracts ? PromptOffset : FVector::ZeroVector);
	}
	if (FrontArrow)
	{
		FrontArrow->SetVisibility(bInteracts && bLimitFront);
	}
#endif
}

void AKzInteractiveDialogue::BeginPlay()
{
	Super::BeginPlay();

	Interactable->Shape = Shape;
	Interactable->PromptText = PromptText;
	Interactable->bOverrideNearbyPromptText = !NearbyPromptText.IsEmpty();
	Interactable->NearbyPromptText = NearbyPromptText;
	Interactable->NearbyMargin = NearbyMargin;
	Interactable->bOverridePromptOffset = true;
	Interactable->PromptOffset = PromptOffset;
	Interactable->bOverrideFacingAngle = bOverrideFacingAngle;
	Interactable->FacingAngle = FacingAngle;
	Interactable->bIsDynamicInteraction = GetAttachParentActor() != nullptr;
	Interactable->bRequiresInteractionSpot = bApproach;
	Interactable->InteractionSpot.ComponentName = GET_MEMBER_NAME_CHECKED(ThisClass, Interactable);
	Interactable->InteractionSpot.RelativeLocation = ApproachSpot.GetLocation();
	Interactable->InteractionSpot.RelativeRotation = ApproachSpot.Rotator();

	// The class's own: the instanced conditions of a placed copy stay as they were when it was placed
	for (const FKzInteractionRule& Rule : GetClass()->GetDefaultObject<AKzInteractiveDialogue>()->Rules)
	{
		FKzInteractionRule& Copy = Interactable->Rules.Add_GetRef(Rule);
		Copy.Requirement = Rule.Requirement.Clone(Interactable);
	}

	if (StartsOn == EKzInteractiveDialogueStart::Interact)
	{
		Interactable->SetActive(true);
	}
	else if (StartsOn == EKzInteractiveDialogueStart::Enter || StartsOn == EKzInteractiveDialogueStart::Stay)
	{
		Sensor->Shape = Shape;
		Sensor->OnObjectBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleEntered);
		Sensor->OnObjectEndOverlap.AddUniqueDynamic(this, &ThisClass::HandleLeft);
		Sensor->SetActive(true);
	}
}

void AKzInteractiveDialogue::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWaitingInside();
	if (bPlaying)
	{
		Release();
	}

	Super::EndPlay(EndPlayReason);
}

bool AKzInteractiveDialogue::Start(AActor* ForPlayer)
{
	if (GetNetMode() == NM_Client)
	{
		return false;
	}
	if (!HasActorBegunPlay())
	{
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakPlayer = TWeakObjectPtr<AActor>(ForPlayer)]()
		{
			Start(WeakPlayer.Get());
		}));
		return true;
	}

	const AActor* Player = ForPlayer ? ForPlayer : UGameplayStatics::GetPlayerPawn(this, 0);
	UKzInteractorComponent* Interactor = Player ? Player->FindComponentByClass<UKzInteractorComponent>() : nullptr;
	if (!Interactor)
	{
		return false;
	}

	// The interactable answers for the rules, and for the rest only while it is offered
	const TGuardValue<bool> AnySide(bFromAnySide, true);
	FGameplayTag Reason;
	if (!Interactable->CanInteract(Interactor) || !Interactable->GetAvailability(Interactor, Reason) || !CanOffer(Interactor) || !IsAvailable(Interactor))
	{
		return false;
	}

	Begin(Interactor);
	return true;
}

void AKzInteractiveDialogue::Stop()
{
	End(EKzInteractiveDialogueEnd::Cut);
}

bool AKzInteractiveDialogue::CanInteract_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable)
{
	const AActor* Player = Interactor ? Interactor->GetOwner() : nullptr;
	if (bLimitFront && !bFromAnySide && Player && FKzMath::GetHorizontalAngle(GetActorForwardVector(), Player->GetActorLocation() - GetActorLocation()) > FrontAngle * 0.5f)
	{
		return false;
	}
	return CanOffer(Interactor) && (WhenUnavailable == EKzInteractionRuleFail::Block || IsAvailable(Interactor));
}

bool AKzInteractiveDialogue::GetInteractionAvailability_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable, FGameplayTag& OutReason)
{
	if (IsAvailable(Interactor))
	{
		return true;
	}
	OutReason = UnavailableReason;
	return false;
}

EKzInteractionResult AKzInteractiveDialogue::GetInteractionResult_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable)
{
	// Over at once, so the player can use anything else while it plays
	return EKzInteractionResult::Completed;
}

void AKzInteractiveDialogue::OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* InInteractable, const FKzInteraction& Interaction)
{
	if (GetNetMode() != NM_Client)
	{
		Begin(Interactor);
	}
}

bool AKzInteractiveDialogue::PlaysSomething(const FKzInteractiveDialogueEntry& Entry) const
{
	return Entry.Content.Type == EKzDialogueContentType::None ? !StartAction.Tasks.IsEmpty() : Entry.Content.IsSet();
}

int32 AKzInteractiveDialogue::FindContent(UKzInteractorComponent* Interactor)
{
	const FScriptableContext Context = KzInteraction::MakeContext(Interactor, Interactable);
	for (int32 Index = 0; Index < Contents.Num(); ++Index)
	{
		const FKzInteractiveDialogueEntry& Entry = Contents[Index];
		const bool bHasTimesLeft = Entry.Times <= 0 || GetTimesPlayed(Index) < Entry.Times;
		if (bHasTimesLeft && PlaysSomething(Entry) && (Entry.When.IsEmpty() || FScriptableRequirement::EvaluateRequirement(this, Entry.When, Context)))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool AKzInteractiveDialogue::CanOffer(UKzInteractorComponent* Interactor)
{
	return !bPlaying && !IsCoolingDown() && FindContent(Interactor) != INDEX_NONE;
}

bool AKzInteractiveDialogue::IsAvailable(UKzInteractorComponent* Interactor)
{
	return AvailableWhen.IsEmpty() || FScriptableRequirement::EvaluateRequirement(this, AvailableWhen, KzInteraction::MakeContext(Interactor, Interactable));
}

bool AKzInteractiveDialogue::IsCoolingDown() const
{
	return GetWorld()->GetTimeSeconds() < CooldownEnd;
}

bool AKzInteractiveDialogue::IsChannelBusy() const
{
	const UKzDialogueSubsystem* Subsystem = GetWorld()->GetSubsystem<UKzDialogueSubsystem>();
	const UKzDialoguePlayer* Player = Subsystem ? Subsystem->FindPlayer(Channel, const_cast<ThisClass*>(this)) : nullptr;
	return Player && Player->IsPlaying();
}

void AKzInteractiveDialogue::Begin(UKzInteractorComponent* Interactor)
{
	const int32 Found = bPlaying ? INDEX_NONE : FindContent(Interactor);
	if (Found == INDEX_NONE)
	{
		return;
	}

	bPlaying = true;
	PlayingContent = Found;
	PlayingFor = Interactor;
	const FKzInteractiveDialogueEntry& Entry = Contents[Found];
	APawn* Pawn = Cast<APawn>(Interactor->GetOwner());

	// First, so whatever follows the mode cuts what played before and not this
	APlayerController* Controller = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	if (Entry.bCinematic && Controller)
	{
		FKzCinematicSettings Settings;
		Settings.bHidePlayer = Entry.bHidePlayer;
		Settings.bBlockInput = bBlockPlayerInput;
		Settings.HiddenUILayers = HiddenUILayers;
		CinematicPlayer = Controller;
		UKzCinematicSubsystem::PushCinematicMode(Controller, this, Settings);
	}

	if (bPlaying && !StartAction.Tasks.IsEmpty())
	{
		UScriptableActionRunner* Run = FScriptableAction::RunCopy(this, StartAction, KzInteraction::MakeContext(Interactor, Interactable));
		if (bPlaying)
		{
			StartRun = Run;
		}
		else if (Run)
		{
			Run->Reset();
		}
	}

	// The mode or the action may have stopped it already
	if (!bPlaying)
	{
		return;
	}

	GetWorldTimerManager().SetTimer(WatchTimer, this, &ThisClass::Watch, WatchInterval, true);
	if (Entry.Content.Type == EKzDialogueContentType::None)
	{
		return;
	}

	Playback = UKzAsyncPlayDialogueContent::PlayDialogueContent(this, Entry.Content, Channel, Priority, this, Pawn);
	if (WhenCut == EKzInteractiveDialogueCut::Resume && CutContent == Found)
	{
		Playback->SetResumeState(CutState);
	}
	Playback->Ended.AddDynamic(this, &ThisClass::HandleContentEnded);
	Playback->Activate();
}

void AKzInteractiveDialogue::Watch()
{
	UKzInteractorComponent* Interactor = PlayingFor.Get();
	const AActor* Player = Interactor ? Interactor->GetOwner() : nullptr;
	if (!Player)
	{
		Stop();
		return;
	}
	if (bCutWhenLeaving && StartsOn != EKzInteractiveDialogueStart::Stay && FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) > FMath::Square(CutDistance))
	{
		End(EKzInteractiveDialogueEnd::Left);
		return;
	}

	for (FKzInteractionRule& Rule : Interactable->Rules)
	{
		if (!Rule.bEndIfFails)
		{
			continue;
		}
		KzInteraction::FillContext(Rule.Requirement, Interactor, Interactable);
		if (!FScriptableRequirement::EvaluateRequirement(Interactor, Rule.Requirement))
		{
			Stop();
			return;
		}
	}

	if (!Playback && !(StartRun && StartRun->IsRunning()))
	{
		End(EKzInteractiveDialogueEnd::Completed);
	}
}

void AKzInteractiveDialogue::End(EKzInteractiveDialogueEnd Result, FName Exit)
{
	if (!bPlaying)
	{
		return;
	}

	const UKzAsyncPlayDialogueContent* Played = Playback;
	UKzInteractorComponent* Interactor = PlayingFor.Get();
	const bool bFirstTime = !TimesPlayed.ContainsByPredicate([](int32 Times) { return Times > 0; });
	Release();

	if (Result == EKzInteractiveDialogueEnd::Completed)
	{
		if (TimesPlayed.Num() < Contents.Num())
		{
			TimesPlayed.SetNumZeroed(Contents.Num());
		}
		++TimesPlayed[PlayingContent];
		CutContent = INDEX_NONE;
		CutState = FKzDialogueGraphState();
	}
	else if (Result != EKzInteractiveDialogueEnd::Rejected)
	{
		CutContent = PlayingContent;
		CutState = Played ? Played->GetInterruptedState() : FKzDialogueGraphState();
	}

	if (Result != EKzInteractiveDialogueEnd::Rejected)
	{
		CooldownEnd = GetWorld()->GetTimeSeconds() + Cooldown;
	}
	else if (StartsOn == EKzInteractiveDialogueStart::Stay)
	{
		CooldownEnd = GetWorld()->GetTimeSeconds() + RejectedInterval;
	}

	// Last, as it may start this again
	if (!EndAction.Tasks.IsEmpty())
	{
		FScriptableContext Context = KzInteraction::MakeContext(Interactor, Interactable);
		Context.SetProperty(CompletedContext, Result == EKzInteractiveDialogueEnd::Completed);
		Context.SetProperty(ResultContext, Result);
		Context.SetProperty(FirstTimeContext, bFirstTime);
		Context.SetProperty(ExitContext, Exit);
		FScriptableAction::RunCopy(this, EndAction, Context);
	}
}

void AKzInteractiveDialogue::Release()
{
	bPlaying = false;
	GetWorldTimerManager().ClearTimer(WatchTimer);

	if (UKzAsyncPlayDialogueContent* Playing = Playback)
	{
		Playback = nullptr;
		Playing->Ended.RemoveAll(this);
		Playing->Stop();
	}
	if (UScriptableActionRunner* Run = StartRun)
	{
		StartRun = nullptr;
		Run->Reset();
	}
	if (APlayerController* Player = CinematicPlayer.Get())
	{
		UKzCinematicSubsystem::RemoveCinematicMode(Player, this);
	}
	CinematicPlayer.Reset();
}

void AKzInteractiveDialogue::HandleContentEnded(EKzDialogueContentResult Result, FName Exit)
{
	switch (Result)
	{
	case EKzDialogueContentResult::Completed:
		End(EKzInteractiveDialogueEnd::Completed, Exit);
		break;
	case EKzDialogueContentResult::Cut:
		End(EKzInteractiveDialogueEnd::Cut);
		break;
	case EKzDialogueContentResult::Rejected:
		End(EKzInteractiveDialogueEnd::Rejected);
		break;
	}
}

void AKzInteractiveDialogue::HandleEntered(const FKzOverlapResult& OverlapInfo)
{
	const APawn* Pawn = Cast<APawn>(OverlapInfo.Actor.Get());
	if (Pawn && Pawn->IsPlayerControlled() && (StartsOn == EKzInteractiveDialogueStart::Stay || (!bPlaying && !IsCoolingDown())))
	{
		WaitingInside = OverlapInfo.Actor;
		TryEnter();
	}
}

void AKzInteractiveDialogue::HandleLeft(const FKzOverlapResult& OverlapInfo)
{
	if (WaitingInside == OverlapInfo.Actor)
	{
		StopWaitingInside();
		if (StartsOn == EKzInteractiveDialogueStart::Stay && bCutWhenLeaving)
		{
			End(EKzInteractiveDialogueEnd::Left);
		}
	}
}

void AKzInteractiveDialogue::TryEnter()
{
	AActor* Inside = WaitingInside.Get();
	if (Inside && StartsOn == EKzInteractiveDialogueStart::Stay)
	{
		// It goes on trying until they leave
		if (!bPlaying && !IsCoolingDown() && !IsChannelBusy())
		{
			Start(Inside);
		}
	}
	else if (!Inside || bPlaying || Start(Inside))
	{
		StopWaitingInside();
		return;
	}

	if (!GetWorldTimerManager().IsTimerActive(EnterTimer))
	{
		GetWorldTimerManager().SetTimer(EnterTimer, this, &ThisClass::TryEnter, EnterInterval, true);
	}
}

void AKzInteractiveDialogue::StopWaitingInside()
{
	WaitingInside.Reset();
	GetWorldTimerManager().ClearTimer(EnterTimer);
}

#if WITH_EDITOR
void AKzInteractiveDialogue::CheckForErrors()
{
	Super::CheckForErrors();

	if (Contents.IsEmpty() || Contents.ContainsByPredicate([this](const FKzInteractiveDialogueEntry& Entry) { return !PlaysSomething(Entry); }))
	{
		FMessageLog(TEXT("MapCheck")).Warning()->AddToken(FUObjectToken::Create(this))->AddToken(FTextToken::Create(LOCTEXT("NothingToPlay", "has a content with nothing to play: pick what it plays, or give None a Start Action.")));
	}
}

bool AKzInteractiveDialogue::CanPreview(const UMovieSceneSequence& InSequence) const
{
	TSet<const UKzDialogueGraph*> Visited;
	return Contents.ContainsByPredicate([&InSequence, &Visited](const FKzInteractiveDialogueEntry& Entry)
		{
			const FKzDialogueContent& Content = Entry.Content;
			return (Content.Type == EKzDialogueContentType::Sequence && Content.Sequence.Get() == &InSequence)
				|| (Content.Type == EKzDialogueContentType::Graph && GraphPlaysSequence(Content.Graph, InSequence, Visited));
		});
}

FTransform AKzInteractiveDialogue::GetPreviewSpot() const
{
	const bool bApproaches = bApproach && StartsOn == EKzInteractiveDialogueStart::Interact;
	return bApproaches ? ApproachSpot * GetActorTransform() : GetActorTransform();
}
#endif

#undef LOCTEXT_NAMESPACE