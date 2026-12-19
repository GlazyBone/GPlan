// Copyright GPlan Project. All Rights Reserved.


#include "Framework/GPPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystem/GPGameplayTags.h"

AGPPlayerState::AGPPlayerState()
{
	//创建技能系统组件，并开启网络复制
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	//玩家采用Mixed：自己接收完整GE/冷却，其他客户端只收最小同步
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	//创建属性集
	AttributeSet = CreateDefaultSubobject<UGPAttributeSet>(TEXT("AttributeSet"));

	//设置PlayerState的网络更新频率为100Hz，保证客户端预测的流畅性
	SetNetUpdateFrequency(100.0f);
}

UAbilitySystemComponent* AGPPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AGPPlayerState::PrepareForPawn(APawn* InPawn)
{
	if (!InPawn || !AbilitySystemComponent || !AttributeSet) { return; }
	const bool bNewPawn = !bHasAvatarPawn || LastAvatarPawn.Get() != InPawn;
	if (HasAuthority() && bNewPawn && bLifeEndedByDeath)
	{
		AbilitySystemComponent->CancelAllAbilities();
		AbilitySystemComponent->RemoveActiveEffects(FGameplayEffectQuery());
		AbilitySystemComponent->RemoveLooseGameplayTag(GPGameplayTags::State_Dead);
		AttributeSet->SetHP(AttributeSet->GetMaxHP());
		bLifeEndedByDeath = false;
	}
	LastAvatarPawn = InPawn;
	bHasAvatarPawn = true;
}

void AGPPlayerState::NotifyPawnDeath()
{
	bLifeEndedByDeath = true;
}
