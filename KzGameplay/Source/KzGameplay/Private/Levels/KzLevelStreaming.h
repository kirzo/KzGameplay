// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/LevelStreamingDynamic.h"
#include "KzLevelStreaming.generated.h"

/** A level of the Level Graph as it is loaded to be played. The one open in the editor is copied from it, with the changes not saved yet. */
UCLASS()
class UKzLevelStreaming : public ULevelStreamingDynamic
{
	GENERATED_BODY()

protected:
	virtual bool RequestLevel(UWorld* PersistentWorld, bool bAllowLevelLoadRequests, EReqLevelBlock BlockPolicy) override;
};