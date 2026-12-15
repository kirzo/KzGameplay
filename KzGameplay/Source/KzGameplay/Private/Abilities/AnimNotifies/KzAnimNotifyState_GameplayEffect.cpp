// Copyright 2026 kirzo

#include "Abilities/AnimNotifies/KzAnimNotifyState_GameplayEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ObjectKey.h"

namespace
{
	/** Per owner and window, the effects its open windows applied, so overlapping ones each remove their own. */
	using FKzEffectWindowKey = TPair<TObjectKey<UAbilitySystemComponent>, TObjectKey<UAnimNotifyState>>;
	TMap<FKzEffectWindowKey, TArray<FActiveGameplayEffectHandle>> AppliedEffects;

	UAbilitySystemComponent* FindASC(const USkeletalMeshComponent* MeshComp)
	{
		return MeshComp ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	}
}

UKzAnimNotifyState_GameplayEffect::UKzAnimNotifyState_GameplayEffect()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(100, 149, 237, 255);
#endif
}

void UKzAnimNotifyState_GameplayEffect::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	UAbilitySystemComponent* ASC = FindASC(MeshComp);
	if (!ASC)
	{
		return;
	}

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(Animation);
	const FActiveGameplayEffectHandle Handle = Effect.Apply(*ASC, *ASC, Context);
	if (Handle.IsValid())
	{
		AppliedEffects.FindOrAdd(FKzEffectWindowKey(ASC, this)).Add(Handle);
	}
}

void UKzAnimNotifyState_GameplayEffect::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	UAbilitySystemComponent* ASC = FindASC(MeshComp);
	const FKzEffectWindowKey Key(ASC, this);
	TArray<FActiveGameplayEffectHandle>* Handles = ASC ? AppliedEffects.Find(Key) : nullptr;
	if (!Handles)
	{
		return;
	}

	ASC->RemoveActiveGameplayEffect(Handles->Pop());
	if (Handles->IsEmpty())
	{
		AppliedEffects.Remove(Key);
	}
}

FString UKzAnimNotifyState_GameplayEffect::GetNotifyName_Implementation() const
{
	const FString Name = Effect.GetEffectName();
	return Name.IsEmpty() ? Super::GetNotifyName_Implementation() : Name;
}