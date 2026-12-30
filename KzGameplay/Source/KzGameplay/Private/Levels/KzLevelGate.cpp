// Copyright 2026 kirzo

#include "Levels/KzLevelGate.h"

#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#endif

#define LOCTEXT_NAMESPACE "KzLevelGate"

AKzLevelGate::AKzLevelGate()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));

	SetCanBeDamaged(false);
	bReplicates = false;

#if WITH_EDITORONLY_DATA
	ArrowComponent = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (ArrowComponent)
	{
		ArrowComponent->bTreatAsASprite = true;
		ArrowComponent->bIsScreenSizeScaled = true;
		ArrowComponent->SetupAttachment(RootComponent);
	}

	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/KzGameplay/EditorResources/LevelGate"));
		SpriteComponent->Sprite = SpriteTexture.Get();
		SpriteComponent->bIsScreenSizeScaled = true;
		SpriteComponent->SpriteInfo.Category = TEXT("LevelGates");
		SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("KzSpriteCategory", "LevelGates", "Level Gates");
		SpriteComponent->SetupAttachment(RootComponent);
	}
#endif
}

#if WITH_EDITOR
void AKzLevelGate::CheckForErrors()
{
	Super::CheckForErrors();

	const UKzLevelGraph* Graph = UKzLevelGraph::Get();
	const FKzLevelNode* Level = Graph ? Graph->FindLevelOfGate(Gate.ID) : nullptr;
	const UWorld* Map = GetTypedOuter<UWorld>();

	FText Problem;
	if (!Graph)
	{
		Problem = LOCTEXT("NoGraph", "needs a Level Graph: pick the game's in Project Settings -> Kz Levels.");
	}
	else if (!Gate.ID.IsValid())
	{
		Problem = LOCTEXT("NoGate", "has no gate: pick one of its level in Gate.");
	}
	else if (!Level)
	{
		Problem = LOCTEXT("MissingGate", "has a gate the Level Graph doesn't have.");
	}
	else if (Map && Level->Map.GetLongPackageName() != Map->GetPackage()->GetName())
	{
		Problem = FText::Format(LOCTEXT("OtherLevel", "has a gate of {0}, which is another level."), Level->GetPlaceName());
	}
	else
	{
		for (TActorIterator<AKzLevelGate> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->Gate.ID == Gate.ID)
			{
				Problem = FText::Format(LOCTEXT("SameGate", "is the same gate as {0}: one actor each."), FText::FromString(It->GetActorNameOrLabel()));
				break;
			}
		}
	}

	if (!Problem.IsEmpty())
	{
		FMessageLog(TEXT("MapCheck")).Error()->AddToken(FUObjectToken::Create(this))->AddToken(FTextToken::Create(Problem));
	}
}
#endif

#undef LOCTEXT_NAMESPACE