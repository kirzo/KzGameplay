// Copyright 2026 kirzo

#include "World/KzActionVolume.h"
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "Math/Geometry/Shapes/KzBox.h"
#include "Sensors/KzSensorComponent.h"
#include "ScriptableContext.h"
#include "ScriptableTasks/ScriptableActionRunner.h"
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
	for (const FKzActionVolumeOccupant& Occupant : Occupants)
	{
		if (Occupant.Run)
		{
			Occupant.Run->Reset();
		}
	}
	Occupants.Reset();

	Super::EndPlay(EndPlayReason);
}

void AKzActionVolume::HandleEnter(const FKzOverlapResult& OverlapInfo)
{
	AActor* Actor = OverlapInfo.Actor.Get();
	if (!Actor)
	{
		return;
	}

	FScriptableContext Context;
	Context.SetProperty(InstigatorContext, static_cast<AActor*>(this));
	Context.SetProperty(TargetContext, Actor);

	FKzActionVolumeOccupant& Occupant = Occupants.AddDefaulted_GetRef();
	Occupant.Actor = Actor;
	Occupant.Run = FScriptableAction::RunCopy(this, Action, Context);
}

void AKzActionVolume::HandleLeave(const FKzOverlapResult& OverlapInfo)
{
	const AActor* Actor = OverlapInfo.Actor.Get();
	for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
	{
		// Also those destroyed inside, which the sensor never reports leaving
		const FKzActionVolumeOccupant& Occupant = Occupants[Index];
		if (Occupant.Actor.IsValid() && Occupant.Actor.Get() != Actor)
		{
			continue;
		}

		if (Occupant.Run)
		{
			Occupant.Run->Reset();
		}
		Occupants.RemoveAtSwap(Index);
	}
}