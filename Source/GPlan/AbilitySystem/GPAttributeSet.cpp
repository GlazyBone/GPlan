// Copyright GPlan Project. All Rights Reserved.


#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "Characters/GPCharacterBase.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"
#include "GPlan.h"

UGPAttributeSet::UGPAttributeSet()
{
	InitMaxHP(100.0f);
	InitHP(100.0f);
}

void UGPAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	//GAS有客户端预测机制，HP和MaxHP即使客户端预测与服务器下发值相同，也需要强制触发OnRep所以设定REPNOTIFY_Always
	DOREPLIFETIME_CONDITION_NOTIFY(UGPAttributeSet, HP, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UGPAttributeSet, MaxHP, COND_None, REPNOTIFY_Always);
}

void UGPAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	//如果传进来的值是MaxHP，则保证其最小值为1.0f；如果传进来的值是HP，则保证其范围在0~MaxHP之间
	if (Attribute == GetMaxHPAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
	else if (Attribute == GetHPAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxHP());
	}
}

void UGPAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	if (Attribute == GetMaxHPAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.0f);
	}
}

void UGPAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxHPAttribute() && NewValue < OldValue && GetHP() > NewValue)
	{
		// 仅在 MaxHP 实际下降且 HP 越过新上限时写回，提升上限不会自动回血。
		SetHP(FMath::Max(0.0f, NewValue));
	}
}

void UGPAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	//如果传进来的属性是HP，则保证其范围在0~MaxHP之间
	if (Data.EvaluatedData.Attribute == GetHPAttribute())
	{
		SetHP(FMath::Clamp(GetHP(), 0.0f, GetMaxHP()));
		return;
	}
	//如果传进来的属性是Damage，则进行伤害结算
	if (Data.EvaluatedData.Attribute == GetDamageAttribute())
	{
		const float LocalDamage = GetDamage();
		SetDamage(0.0f); //Meta Attribute消费完必须立刻清零，防止残留

		if (LocalDamage <= 0.0f) { return; }

		//如果目标处于无敌状态，则免疫伤害
		if (Data.Target.HasMatchingGameplayTag(GPGameplayTags::State_Invulnerable))
		{
			UE_LOG(LogGP, Verbose, TEXT("[%s] 处于无敌状态，免疫 %f 点伤害"), *GetNameSafe(Data.Target.GetAvatarActor()), LocalDamage);
			return;
		}

		//已死亡目标不再重复扣血与通知
		if (Data.Target.HasMatchingGameplayTag(GPGameplayTags::State_Dead)) { return; }

		//进行血量计算
		const float NewHP = FMath::Clamp(GetHP() - LocalDamage, 0.0f, GetMaxHP());
		SetHP(NewHP);

		//如果血量降为0，则触发死亡处理
		if (NewHP <= 0.0f)
		{
			if (AGPCharacterBase* TargetCharacter = Cast<AGPCharacterBase>(Data.Target.GetAvatarActor()))
			{
				//把死亡处理交给角色类去做，传入伤害来源和伤害制造者
				const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
				TargetCharacter->HandleDeath(Context.GetOriginalInstigator(), Context.GetEffectCauser());
			}
		}
	}
}

void UGPAttributeSet::OnRep_HP(const FGameplayAttributeData& OldHP)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UGPAttributeSet, HP, OldHP);
}

void UGPAttributeSet::OnRep_MaxHP(const FGameplayAttributeData& OldMaxHP)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UGPAttributeSet, MaxHP, OldMaxHP);
}

