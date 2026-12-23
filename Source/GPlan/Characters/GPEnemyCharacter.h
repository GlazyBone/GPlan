// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Characters/GPCharacterBase.h"
#include "GPEnemyCharacter.generated.h"

class UBehaviorTree;
class UGPWeaponComponent;

/** 可移动敌人。感知与追击参数按敌人蓝图配置，移动速度沿用 CharacterMovement。 */
UCLASS()
class GPLAN_API AGPEnemyCharacter : public AGPCharacterBase
{
	GENERATED_BODY()

public:
	AGPEnemyCharacter();

	/** 敌人装备的武器组件。 */
	UGPWeaponComponent* GetWeaponComponent() const { return WeaponComponent; }

	/** 由权威端控制器在接管时启动，黑板由行为树指定。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI")
	TObjectPtr<UBehaviorTree> EnemyBehaviorTree;

	/** 首次发现玩家的视距，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Sight", meta = (ClampMin = "1.0", Units = "cm"))
	float SightRadius = 2000.f;

	/** 已发现目标的最大保持视距，单位 cm，不小于 SightRadius。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Sight", meta = (ClampMin = "1.0", Units = "cm"))
	float LoseSightRadius = 2400.f;

	/** 前向至视野边缘的半角，单位度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Sight", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float SightHalfAngle = 75.f;

	/** 追击停止距离，按两角色中心的水平距离计算，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Chase", meta = (ClampMin = "1.0", Units = "cm"))
	float StopDistance = 600.f;

	/** 停下后需在停止距离外额外拉开多少才重新追击，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI|Chase", meta = (ClampMin = "0.0", Units = "cm"))
	float ResumeExtraDistance = 100.f;

protected:
	/** 默认武器和角色挂点在敌人蓝图配置。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UGPWeaponComponent> WeaponComponent;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser) override;
};
