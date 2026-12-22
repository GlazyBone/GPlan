//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Characters/GPCharacterBase.h"
#include "GPEnemyDummy.generated.h"


class UGPHealthComponent;
class UAnimMontage;
class UWidgetComponent;
class UGPHealthBarWidget;


UCLASS()
class GPLAN_API AGPEnemyDummy : public AGPCharacterBase
{
	GENERATED_BODY()

public:
	AGPEnemyDummy();

protected:
	virtual void BeginPlay() override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;
	virtual void OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser) override;

protected:
	/** 血量组件 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UGPHealthComponent> HealthComponent;

    /** 死亡动画 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death")
    TObjectPtr<UAnimMontage> DeathMontage;

	/** Dummy 屏幕空间血条组件。Widget 类由敌人蓝图指定。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UWidgetComponent> HealthBarWidgetComponent;

	/** 头顶血条相对 Actor 根组件的偏移，单位为厘米。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	FVector HealthBarOffset = FVector(0.0f, 0.0f, 120.0f);

	/** Dummy 血条 Widget Blueprint 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UGPHealthBarWidget> HealthBarWidgetClass;

};
