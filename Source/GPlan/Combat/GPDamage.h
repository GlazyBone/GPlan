// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "GameplayEffectTypes.h"

class APawn;
class UAbilitySystemComponent;
class UGameplayEffect;

namespace GPDamage
{
	UAbilitySystemComponent* FindTargetASC(AActor* Target, const APawn* Instigator, const UAbilitySystemComponent* Source);

	/** 构建既有 Data.Damage 效果。延迟命中的弹丸可以在命中前保存来源上下文。 */
	FGameplayEffectSpecHandle MakeSpec(UAbilitySystemComponent& Source, APawn* Instigator, AActor& Causer,
		TSubclassOf<UGameplayEffect> EffectClass, float Damage, const FHitResult* Hit = nullptr);
}
