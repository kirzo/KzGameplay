// Copyright 2026 kirzo

#include "Abilities/AnimNotifies/KzAnimNotify_ApplyGameplayEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"

UKzAnimNotify_ApplyGameplayEffect::UKzAnimNotify_ApplyGameplayEffect()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(100, 149, 237, 255);
#endif
}

void UKzAnimNotify_ApplyGameplayEffect::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr)
	{
		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddSourceObject(Animation);
		Effect.Apply(*ASC, *ASC, Context);
	}
}

FString UKzAnimNotify_ApplyGameplayEffect::GetNotifyName_Implementation() const
{
	const FString Name = Effect.GetEffectName();
	return Name.IsEmpty() ? Super::GetNotifyName_Implementation() : Name;
}