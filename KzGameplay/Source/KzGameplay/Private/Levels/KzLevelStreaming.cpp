// Copyright 2026 kirzo

#include "Levels/KzLevelStreaming.h"

#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"

bool UKzLevelStreaming::RequestLevel(UWorld* PersistentWorld, bool bAllowLevelLoadRequests, EReqLevelBlock BlockPolicy)
{
#if WITH_EDITOR
	bool bOpenInEditor = false;
	if (PersistentWorld->IsPlayInEditor() && !GetLoadedLevel())
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			bOpenInEditor |= Context.WorldType == EWorldType::Editor && Context.World() && Context.World()->GetPackage()->GetFName() == PackageNameToLoad;
		}
	}

	if (UWorld* Copy = bOpenInEditor ? UWorld::DuplicateWorldForPIE(PackageNameToLoad.ToString(), PersistentWorld) : nullptr)
	{
		// With the name this one goes by, as the copy of the last time may still be around, and what refers to it by name
		const FString Path = Copy->GetPathName();
		Copy->GetPackage()->Rename(*GetWorldAssetPackageName(), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
		FSoftObjectPathFixupArchive(Path, Copy->GetPathName()).Fixup(Copy);

		SetLoadedLevel(Copy->PersistentLevel);
		OnLevelLoaded.Broadcast();
		return true;
	}
#endif

	return Super::RequestLevel(PersistentWorld, bAllowLevelLoadRequests, BlockPolicy);
}