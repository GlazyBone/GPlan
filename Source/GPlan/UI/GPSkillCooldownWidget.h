// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Components/SlateWrapperTypes.h"
#include "GPSkillCooldownWidget.generated.h"

/** 技能栏中的单个冷却控件。每个实例观察本地玩家身上的一个冷却标签。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPSkillCooldownWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 选择冷却 GE 授予目标的标签，如 Cooldown.RadialBurst。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cooldown", meta = (Categories = "Cooldown"))
	FGameplayTag CooldownTag;

	/** 时间单位为秒。剩余比例从 1 降至 0，冷却结束时三个值均为 0。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Cooldown")
	void OnCooldownUpdated(float RemainingSeconds, float DurationSeconds, float RemainingFraction);

private:
	void BindStoryState();
	void UnbindStoryState();
	void HandleStoryChanged(const struct FGPCampaignUnlocks& Added);
	void RefreshStoryVisibility();
	TWeakObjectPtr<class AGPPlayerState> StoryState;
	FDelegateHandle StoryChangedHandle;
	ESlateVisibility UnlockedVisibility = ESlateVisibility::Visible;
	bool bStoryHidden = false;
	void BindToPlayerASC();
	void UnbindFromPlayerASC();
	void HandleCooldownTagChanged(const FGameplayTag InTag, int32 NewCount);
	void RefreshCooldown();
	void ClearCooldownTimer();

	UPROPERTY(Transient)
	TObjectPtr<class UAbilitySystemComponent> BoundASC;
	FDelegateHandle CooldownTagChangedHandle;
	FTimerHandle CooldownRefreshTimer;
};