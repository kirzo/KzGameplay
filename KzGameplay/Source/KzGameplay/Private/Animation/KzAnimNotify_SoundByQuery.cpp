// Copyright 2026 kirzo

#include "Animation/KzAnimNotify_SoundByQuery.h"
#include "Components/SkeletalMeshComponent.h"
#include "Equipment/KzEquipmentComponent.h"
#include "Equipment/KzEquipmentTags.h"
#include "Items/Fragments/KzItemFragment_Database.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

UKzAnimNotify_SoundByQuery::UKzAnimNotify_SoundByQuery()
{
	Slot = KzTags::Equipment::Slot_Hand_Main;
}

void UKzAnimNotify_SoundByQuery::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!Owner)
	{
		return;
	}

	const UKzEquipmentComponent* Equipment = Slot.IsValid() ? Owner->FindComponentByClass<UKzEquipmentComponent>() : nullptr;
	const FKzItemInstance* Equipped = Equipment ? Equipment->FindItemInSlot(Slot) : nullptr;
	const UKzItemDefinition* Item = Equipped && Equipped->IsValid() ? Equipped->ItemDef.Get() : nullptr;

	if (USoundBase* Sound = UKzItemFragment_Database::ResolveFor(Item, Owner, Query, TSoftObjectPtr<USoundBase>()).LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(MeshComp, Sound, MeshComp->GetComponentLocation(), VolumeMultiplier);
	}
}

FString UKzAnimNotify_SoundByQuery::GetNotifyName_Implementation() const
{
	return Query.RequireTags.IsEmpty() ? TEXT("Sound (By Query)") : FString::Printf(TEXT("Sound (%s)"), *Query.RequireTags.ToStringSimple());
}