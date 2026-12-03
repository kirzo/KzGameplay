// Copyright 2026 kirzo

#include "Save/KzSaveGame.h"
#include "ImageUtils.h"

void UKzSaveHeader::FillHeader_Implementation(UGameInstance* GameInstance)
{
}

UTexture2D* UKzSaveHeader::GetThumbnail()
{
	if (!ThumbnailTexture && !Thumbnail.IsEmpty())
	{
		ThumbnailTexture = FImageUtils::ImportBufferAsTexture2D(Thumbnail);
	}
	return ThumbnailTexture;
}