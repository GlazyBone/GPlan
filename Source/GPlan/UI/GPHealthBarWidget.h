// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GPHealthBarWidget.generated.h"

class AGPCharacterBase;

/** 玩家 HUD 和敌人头顶血条共用的只读视图，样式由 Widget Blueprint 决定。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 指定观察目标。传空清除显示，重复指定同一目标不应增加订阅。 */
	UFUNCTION(BlueprintCallable, Category = "HP")
	void SetTargetCharacter(AGPCharacterBase* InCharacter);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 蓝图用 Percent（0 到 1）更新进度条，可选显示当前值和上限。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "HP")
	void OnHealthUpdated(float CurrentHP, float MaxHP, float Percent);

private:
	UFUNCTION()
	void HandleHPChanged(float CurrentHP, float MaxHP, float HPDelta);
	UFUNCTION()
	void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	void UnbindTarget();
	void RefreshHealth();

	/** UI 不延长 Pawn 的生命周期。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AGPCharacterBase> TargetCharacter;
};
