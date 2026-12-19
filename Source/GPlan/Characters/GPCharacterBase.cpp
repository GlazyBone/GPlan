// Copyright GPlan Project. All Rights Reserved.


#include "Characters/GPCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "GameplayEffectTypes.h"
#include "Net/UnrealNetwork.h"
#include "GPlan.h"
#include "GameFramework/Actor.h"
#include "Framework/GPPlayerState.h"

AGPCharacterBase::AGPCharacterBase()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AGPCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGPCharacterBase, bIsDead);
}

UAbilitySystemComponent* AGPCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AGPCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeAbilityActorInfo();
	Super::EndPlay(EndPlayReason);
}

float AGPCharacterBase::GetHP() const
{
	return AttributeSet ? AttributeSet->GetHP() : 0.0f;
}

float AGPCharacterBase::GetMaxHP() const
{
	return AttributeSet ? AttributeSet->GetMaxHP() : 0.0f;
}

void AGPCharacterBase::InitializeAbilityActorInfo(AActor* OwnerActor, UAbilitySystemComponent* InAbilitySystemComponent, UGPAttributeSet* InAttributeSet)
{
	if (!OwnerActor || !InAbilitySystemComponent || !InAttributeSet) { return; }
	if (AbilitySystemComponent &&
		(AbilitySystemComponent != InAbilitySystemComponent ||
		 AbilitySystemComponent->GetOwnerActor() != OwnerActor ||
		 AbilitySystemComponent->GetAvatarActor() != this))
	{
		UninitializeAbilityActorInfo();
	}
	AbilitySystemComponent = InAbilitySystemComponent;
	AttributeSet = InAttributeSet;
	if (AbilitySystemComponent->GetOwnerActor() != OwnerActor || AbilitySystemComponent->GetAvatarActor() != this)
	{
		AbilitySystemComponent->InitAbilityActorInfo(OwnerActor, this);
	}
	if (!HPChangedDelegateHandle.IsValid())
	{
		HPChangedDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGPAttributeSet::GetHPAttribute())
			.AddUObject(this, &AGPCharacterBase::HandleHPAttributeChanged);
		MaxHPChangedDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGPAttributeSet::GetMaxHPAttribute())
			.AddUObject(this, &AGPCharacterBase::HandleHPAttributeChanged);
	}
	bOwnsAbilitySystemComponent = (OwnerActor == this);
	UE_LOG(LogGP, Display, TEXT("[%s] GAS initialized Owner=%s Avatar=%s HP=%.1f/%.1f"),
		*GetNameSafe(this), *GetNameSafe(AbilitySystemComponent->GetOwnerActor()),
		*GetNameSafe(AbilitySystemComponent->GetAvatarActor()), GetHP(), GetMaxHP());
}

void AGPCharacterBase::UnbindAttributeCallbacks()
{
	if (AbilitySystemComponent)
	{
		if (HPChangedDelegateHandle.IsValid())
		{
			AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGPAttributeSet::GetHPAttribute()).Remove(HPChangedDelegateHandle);
		}
		if (MaxHPChangedDelegateHandle.IsValid())
		{
			AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UGPAttributeSet::GetMaxHPAttribute()).Remove(MaxHPChangedDelegateHandle);
		}
	}
	HPChangedDelegateHandle.Reset();
	MaxHPChangedDelegateHandle.Reset();
}

void AGPCharacterBase::UninitializeAbilityActorInfo()
{
	UnbindAttributeCallbacks();
	// Pawn 更换后旧 Pawn 可能晚于新 Pawn 结束生命周期，不能清掉新 Avatar 的 ActorInfo。
	if (AbilitySystemComponent && AbilitySystemComponent->GetAvatarActor() == this)
	{
		AbilitySystemComponent->ClearActorInfo();
	}
	// 敌人 ASC 是本角色的默认子对象，保留基类引用直到对象销毁。
	if (!bOwnsAbilitySystemComponent)
	{
		AbilitySystemComponent = nullptr;
		AttributeSet = nullptr;
	}
}

void AGPCharacterBase::HandleHPAttributeChanged(const FOnAttributeChangeData& Data)
{
	const float Delta = (Data.Attribute == UGPAttributeSet::GetHPAttribute()) ? (Data.NewValue - Data.OldValue) : 0.0f;
	OnHPChanged.Broadcast(GetHP(), GetMaxHP(), Delta);
}

void AGPCharacterBase::HandleDeath(AActor* DamageInstigator, AActor* DamageCauser)
{
	// 单次防重入：同一帧多发子弹命中时绝对只触发一次死亡
	if (bIsDead) { return; }
	bIsDead = true;

	OnDeathStarted(DamageInstigator, DamageCauser);
	OnDeath.Broadcast(DamageCauser);
}

void AGPCharacterBase::OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->CancelAllAbilities();
		AbilitySystemComponent->AddLooseGameplayTag(GPGameplayTags::State_Dead);
	}
	if (HasAuthority())
	{
		if (AGPPlayerState* OwningGPPlayerState = Cast<AGPPlayerState>(AbilitySystemComponent ? AbilitySystemComponent->GetOwnerActor() : nullptr))
		{
			OwningGPPlayerState->NotifyPawnDeath();
		}
	}
	UE_LOG(LogGP, Display, TEXT("[%s] 进入死亡状态 (Instigator: %s, Causer: %s)"),
		*GetNameSafe(this), *GetNameSafe(DamageInstigator), *GetNameSafe(DamageCauser));
}

void AGPCharacterBase::OnRep_IsDead()
{
	// 为 Phase 7 客户端死亡表现预留：服务端设 bIsDead=true 复制到客户端后也执行视觉停移动/关碰撞
	if (bIsDead)
	{
		OnDeathStarted(nullptr, nullptr);
	}
}
