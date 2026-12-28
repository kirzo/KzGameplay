// Copyright 2026 kirzo

#include "World/KzActionVolume.h"
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "Math/Geometry/Shapes/KzBox.h"
#include "Sensors/KzSensorComponent.h"
#include "ScriptableContext.h"
#include "ScriptableTasks/ScriptableActionRunner.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName InstigatorContext(TEXT("Instigator"));
	const FName TargetContext(TEXT("Target"));
}

AKzActionVolume::AKzActionVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	SensorComponent = CreateDefaultSubobject<UKzSensorComponent>(TEXT("SensorComponent"));
	SensorComponent->Shape = FKzShapeInstance::Make<FKzBox>(FVector(200.0f));
	SensorComponent->bAutoActivate = false;
	RootComponent = SensorComponent;

	Action.AddContextProperty<AActor*>(InstigatorContext);
	Action.AddContextProperty<AActor*>(TargetContext);

	SetCanBeDamaged(false);
	bReplicates = false;

#if WITH_EDITORONLY_DATA
	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/KzGameplay/EditorResources/ActionVolume"));
		SpriteComponent->Sprite = SpriteTexture.Get();
		SpriteComponent->bIsScreenSizeScaled = true;
		SpriteComponent->SpriteInfo.Category = TEXT("Volumes");
		SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("KzSpriteCategory", "Volumes", "Volumes");
		SpriteComponent->SetupAttachment(SensorComponent);
	}
#endif
}

void AKzActionVolume::BeginPlay()
{
	Super::BeginPlay();

	SensorComponent->OnObjectBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleEnter);
	SensorComponent->OnObjectEndOverlap.AddUniqueDynamic(this, &ThisClass::HandleLeave);
	SensorComponent->Activate();
}

void AKzActionVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const TArray<FKzActionVolumeOccupant> Left = MoveTemp(Occupants);
	Occupants.Reset();
	StopRuns(Left);

	Super::EndPlay(EndPlayReason);
}

void AKzActionVolume::HandleEnter(const FKzOverlapResult& OverlapInfo)
{
	if (AActor* Actor = OverlapInfo.Actor.Get())
	{
		Occupants.AddDefaulted_GetRef().Actor = Actor;
		StartRun(Actor);
	}
}

void AKzActionVolume::HandleLeave(const FKzOverlapResult& OverlapInfo)
{
	const AActor* Actor = OverlapInfo.Actor.Get();
	TArray<FKzActionVolumeOccupant> Left;
	for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
	{
		// Also those destroyed inside, which the sensor never reports leaving
		if (!Occupants[Index].Actor.IsValid() || Occupants[Index].Actor.Get() == Actor)
		{
			Left.Add(Occupants[Index]);
			Occupants.RemoveAtSwap(Index);
		}
	}
	StopRuns(Left);
}

FKzActionVolumeOccupant* AKzActionVolume::FindOccupant(const AActor* Actor)
{
	return Actor ? Occupants.FindByPredicate([Actor](const FKzActionVolumeOccupant& Each) { return Each.Actor.Get() == Actor; }) : nullptr;
}

void AKzActionVolume::StartRun(AActor* Actor)
{
	const FKzActionVolumeOccupant* Occupant = FindOccupant(Actor);
	if (!Occupant)
	{
		return;
	}
	if (UScriptableActionRunner* Last = Occupant->Run)
	{
		Last->Reset();
	}

	FScriptableContext Context;
	Context.SetProperty(InstigatorContext, static_cast<AActor*>(this));
	Context.SetProperty(TargetContext, Actor);
	UScriptableActionRunner* Run = FScriptableAction::RunCopy(this, Action, Context);
	if (!Run)
	{
		return;
	}

	// Looked up again: what the action does may have taken the actor out already
	FKzActionVolumeOccupant* Current = FindOccupant(Actor);
	if (!Current)
	{
		Run->Reset();
		return;
	}

	Current->Run = Run;
	if (!bRepeatWhileInside)
	{
		return;
	}
	if (Run->IsRunning())
	{
		Run->OnFinishedNative.AddWeakLambda(this, [this, WeakActor = TWeakObjectPtr<AActor>(Actor)] { Repeat(WeakActor.Get()); });
	}
	else
	{
		Repeat(Actor);
	}
}

void AKzActionVolume::Repeat(AActor* Actor)
{
	if (FKzActionVolumeOccupant* Occupant = FindOccupant(Actor))
	{
		// A rate of 0 would set no timer; this is the next frame
		const float Delay = FMath::Max(RepeatDelay, UE_KINDA_SMALL_NUMBER);
		GetWorldTimerManager().SetTimer(Occupant->RepeatTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakActor = TWeakObjectPtr<AActor>(Actor)] { StartRun(WeakActor.Get()); }), Delay, false);
	}
}

void AKzActionVolume::StopRuns(TConstArrayView<FKzActionVolumeOccupant> Left)
{
	for (const FKzActionVolumeOccupant& Occupant : Left)
	{
		FTimerHandle Timer = Occupant.RepeatTimer;
		GetWorldTimerManager().ClearTimer(Timer);
		if (Occupant.Run)
		{
			Occupant.Run->Reset();
		}
	}
}