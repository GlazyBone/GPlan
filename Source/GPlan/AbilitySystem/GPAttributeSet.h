// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GPAttributeSet.generated.h"

//四合一代码生成宏：给每个变量生成对应的四个操作函数
#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)


UCLASS()
class GPLAN_API UGPAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UGPAttributeSet();

	//登记需要网络同步的属性
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//在属性值被修改前做范围Clamp（任何属性被Gas修改时都会调用此函数）
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	//在GameplayEffect执行后做属性值的后处理（如无敌判断、伤害结算等）
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** 当前血量 */
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|HP", ReplicatedUsing = OnRep_HP)
	FGameplayAttributeData HP;
	ATTRIBUTE_ACCESSORS(UGPAttributeSet, HP)

	/** 最大血量 */
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|HP", ReplicatedUsing = OnRep_MaxHP)
	FGameplayAttributeData MaxHP;
	ATTRIBUTE_ACCESSORS(UGPAttributeSet, MaxHP)

	/** 造成伤害 */
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Damage")
	FGameplayAttributeData Damage;
	ATTRIBUTE_ACCESSORS(UGPAttributeSet, Damage)

protected:
	/** 当前血量回调 */
	UFUNCTION()
	void OnRep_HP(const FGameplayAttributeData& OldHP);

	/** 最大血量回调 */
	UFUNCTION()
	void OnRep_MaxHP(const FGameplayAttributeData& OldMaxHP);
};
