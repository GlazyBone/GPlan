// Copyright GPlan Project. All Rights Reserved.

#include "Combat/GPDamage.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"

UAbilitySystemComponent* GPDamage::FindTargetASC(AActor* Target, const APawn* Instigator, const UAbilitySystemComponent* Source)
{
	const IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(Target);
	if (!TargetInterface) { return nullptr; }
	UAbilitySystemComponent* TargetASC = TargetInterface->GetAbilitySystemComponent();
	const AController* SourceController = Instigator ? Instigator->GetController() : nullptr;
	const APawn* TargetPawn = Cast<APawn>(Target);
	// 当前没有独立阵营系统。同一 ASC 或同一非空 Controller 视为友方。
	return TargetASC == Source || (SourceController && TargetPawn && SourceController == TargetPawn->GetController())
		? nullptr : TargetASC;
}

FGameplayEffectSpecHandle GPDamage::MakeSpec(UAbilitySystemComponent& Source, APawn* Instigator, AActor& Causer,
	TSubclassOf<UGameplayEffect> EffectClass, float Damage, const FHitResult* Hit)
{
	FGameplayEffectContextHandle Context = Source.MakeEffectContext();
	// ASC 默认 Owner 可能是 PlayerState。明确记录实际射手与伤害来源。
	Context.AddInstigator(Instigator, &Causer);
	Context.AddSourceObject(&Causer);
	if (Hit) { Context.AddHitResult(*Hit, true); }
	FGameplayEffectSpecHandle Spec = Source.MakeOutgoingSpec(EffectClass, 1.0f, Context);
	if (Spec.IsValid())
	{
		Spec.Data->SetSetByCallerMagnitude(GPGameplayTags::Data_Damage, Damage);
	}
	return Spec;
}
