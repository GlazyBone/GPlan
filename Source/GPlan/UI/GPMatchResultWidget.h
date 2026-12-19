// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GPMatchResultWidget.generated.h"

class UButton;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRestartRequestedSign);

/** 单局结算面板。控制器提供最终结果，并统一处理重开请求。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPMatchResultWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 在结算时显示本局胜负及最终击杀数。 */
	void SetResult(bool bWon, int32 InEnemiesKilled);

	/** 按钮只发出请求，是否可重开由控制器判断。 */
	UPROPERTY(BlueprintAssignable, Category = "Flow")
	FOnRestartRequestedSign OnRestartRequested;

protected:
	virtual void NativeOnInitialized() override;

private:
	/** 下列控件由 WBP_MatchResult 按名称及类型提供。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TXT_Result;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TXT_Kills;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BTN_Restart;

	UFUNCTION()
	void HandleRestartClicked();
};
