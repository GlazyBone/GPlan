// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPMatchResultWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "GPMatchResultWidget"

void UGPMatchResultWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 同一控件移出视口后再次加入时，无需重新绑定按钮。
	if (BTN_Restart)
	{
		BTN_Restart->OnClicked.AddUniqueDynamic(this, &UGPMatchResultWidget::HandleRestartClicked);
	}
}

void UGPMatchResultWidget::SetResult(bool bWon, int32 InEnemiesKilled)
{
	if (TXT_Result)
	{
		TXT_Result->SetText(bWon ? LOCTEXT("Victory", "胜利") : LOCTEXT("Defeat", "失败"));
	}
	if (TXT_Kills)
	{
		TXT_Kills->SetText(FText::Format(LOCTEXT("Kills", "击杀 {0}"), FText::AsNumber(FMath::Max(0, InEnemiesKilled))));
	}
}

void UGPMatchResultWidget::HandleRestartClicked()
{
	OnRestartRequested.Broadcast();
}

#undef LOCTEXT_NAMESPACE
