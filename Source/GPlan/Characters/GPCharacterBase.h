// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GPCharacterBase.generated.h"

class UAbilitySystemComponent;
class UGPAttributeSet;
struct FOnAttributeChangeData;

// 延续既有委托命名规范，供 UI 与外部系统只读监听
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnCharacterHPChanged, float, CurrentHP, float, MaxHP, float, HPDelta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCharacterDeath, AActor*, DamageCauser);

UCLASS(Abstract)
class GPLAN_API AGPCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AGPCharacterBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "GAS|HP")
	float GetHP() const;

	UFUNCTION(BlueprintPure, Category = "GAS|HP")
	float GetMaxHP() const;

	UFUNCTION(BlueprintPure, Category = "GAS|HP")
	bool IsDead() const { return bIsDead; }

	/** 唯一权威死亡入口：保证只会执行一次死亡处理与通知 */
	void HandleDeath(AActor* DamageInstigator, AActor* DamageCauser);

	UPROPERTY(BlueprintAssignable, Category = "GAS|HP")
	FOnCharacterHPChanged OnHPChanged;

	UPROPERTY(BlueprintAssignable, Category = "GAS|HP")
	FOnCharacterDeath OnDeath;

protected:
	/** 统一设置 ASC、ActorInfo 与属性回调，重复初始化不会重置属性。 */
	void InitializeAbilityActorInfo(AActor* OwnerActor, UAbilitySystemComponent* InAbilitySystemComponent, UGPAttributeSet* InAttributeSet);
	void UnbindAttributeCallbacks();
	void UninitializeAbilityActorInfo();

	/** 子类覆写：处理停移动、关碰撞、播动画、上报 GameMode 等具体死亡表现 */
	virtual void OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser);

	/** 非所有权指针：玩家指向 PlayerState 的子对象，敌人指向自身创建的子对象 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UGPAttributeSet> AttributeSet;

	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "GAS|HP")
	bool bIsDead = false;

	UFUNCTION()
	void OnRep_IsDead();

private:
	void HandleHPAttributeChanged(const FOnAttributeChangeData& Data);

	FDelegateHandle HPChangedDelegateHandle;
	FDelegateHandle MaxHPChangedDelegateHandle;
	bool bOwnsAbilitySystemComponent = false;
};
