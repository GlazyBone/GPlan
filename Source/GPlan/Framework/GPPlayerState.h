// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "GPPlayerState.generated.h"

class UAbilitySystemComponent;
class UGPAttributeSet;

UCLASS()
class GPLAN_API AGPPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AGPPlayerState();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	UGPAttributeSet* GetAttributeSet() const { return AttributeSet; }
	void PrepareForPawn(APawn* InPawn);
	void NotifyPawnDeath();

protected:
	/** 技能系统组件 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	/** 属性集 */
	UPROPERTY()
	TObjectPtr<UGPAttributeSet> AttributeSet;

private:
	TWeakObjectPtr<APawn> LastAvatarPawn;
	bool bHasAvatarPawn = false;
	bool bLifeEndedByDeath = false;
};
