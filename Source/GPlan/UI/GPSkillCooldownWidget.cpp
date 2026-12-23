// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPSkillCooldownWidget.h"
#include "AbilitySystemComponent.h"
#include "Framework/GPPlayerState.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void UGPSkillCooldownWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindToPlayerASC();
	BindStoryState();
}

void UGPSkillCooldownWidget::NativeDestruct()
{
	UnbindStoryState();
	UnbindFromPlayerASC();
	Super::NativeDestruct();
}

void UGPSkillCooldownWidget::BindStoryState()
{
	UnbindStoryState();
	if (CooldownTag != GPGameplayTags::Cooldown_RadialBurst) { return; }
	APlayerController* PC = GetOwningPlayer();
	AGPPlayerState* State = PC ? PC->GetPlayerState<AGPPlayerState>() : nullptr;
	if (!State) { return; }
	StoryState = State;
	StoryChangedHandle = State->OnCampaignUnlocksChanged.AddUObject(this, &UGPSkillCooldownWidget::HandleStoryChanged);
	RefreshStoryVisibility();
}

void UGPSkillCooldownWidget::UnbindStoryState()
{
	if (AGPPlayerState* State = StoryState.Get()) { State->OnCampaignUnlocksChanged.Remove(StoryChangedHandle); }
	StoryState.Reset();
	StoryChangedHandle.Reset();
}

void UGPSkillCooldownWidget::HandleStoryChanged(const FGPCampaignUnlocks& Added)
{
	RefreshStoryVisibility();
}

void UGPSkillCooldownWidget::RefreshStoryVisibility()
{
	const AGPPlayerState* State = StoryState.Get();
	const bool bHide = State && !State->CanUseRadialBurst();
	if (bHide && !bStoryHidden)
	{
		UnlockedVisibility = GetVisibility();
		bStoryHidden = true;
		SetVisibility(ESlateVisibility::Collapsed);
	}
	else if (!bHide && bStoryHidden)
	{
		bStoryHidden = false;
		SetVisibility(UnlockedVisibility);
	}
}

void UGPSkillCooldownWidget::BindToPlayerASC()
{
	UnbindFromPlayerASC();
	APlayerController* PC = GetOwningPlayer();
	AGPPlayerState* PS = PC ? PC->GetPlayerState<AGPPlayerState>() : nullptr;
	UAbilitySystemComponent* ASC = PS ? PS->GetAbilitySystemComponent() : nullptr;
	if (!ASC || !CooldownTag.IsValid())
	{
		OnCooldownUpdated(0.f, 0.f, 0.f);
		return;
	}
	BoundASC = ASC;
	CooldownTagChangedHandle = ASC->RegisterGameplayTagEvent(CooldownTag, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &UGPSkillCooldownWidget::HandleCooldownTagChanged);
	RefreshCooldown();
}

void UGPSkillCooldownWidget::UnbindFromPlayerASC()
{
	ClearCooldownTimer();
	if (IsValid(BoundASC) && CooldownTagChangedHandle.IsValid())
	{
		BoundASC->RegisterGameplayTagEvent(CooldownTag, EGameplayTagEventType::NewOrRemoved).Remove(CooldownTagChangedHandle);
	}
	CooldownTagChangedHandle.Reset();
	BoundASC = nullptr;
}

void UGPSkillCooldownWidget::ClearCooldownTimer()
{
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(CooldownRefreshTimer); }
}

void UGPSkillCooldownWidget::HandleCooldownTagChanged(const FGameplayTag InTag, int32 NewCount)
{
	if (NewCount == 0)
	{
		ClearCooldownTimer();
		OnCooldownUpdated(0.f, 0.f, 0.f);
		return;
	}
	RefreshCooldown();
}

void UGPSkillCooldownWidget::RefreshCooldown()
{
	if (!IsValid(BoundASC) || !CooldownTag.IsValid() || !BoundASC->HasMatchingGameplayTag(CooldownTag))
	{
		ClearCooldownTimer();
		OnCooldownUpdated(0.f, 0.f, 0.f);
		return;
	}
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(CooldownTag));
	const TArray<TPair<float, float>> EffectTimes = BoundASC->GetActiveEffectsTimeRemainingAndDuration(Query);
	float Longest = 0.f;
	float Duration = 0.f;
	for (const TPair<float, float>& EffectTime : EffectTimes)
	{
		if (EffectTime.Key > Longest)
		{
			Longest = EffectTime.Key;
			Duration = EffectTime.Value;
		}
	}
	// 标签通知可能早于效果时长可查的时机。只要标签仍在，就保留同一个刷新计时器。
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (!Timers.IsTimerActive(CooldownRefreshTimer))
		{
			Timers.SetTimer(CooldownRefreshTimer, this, &UGPSkillCooldownWidget::RefreshCooldown, 0.1f, true);
		}
	}
	if (Duration > 0.f)
	{
		OnCooldownUpdated(Longest, Duration, FMath::Clamp(Longest / Duration, 0.f, 1.f));
	}
}
