// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPSkillCooldownWidget.h"
#include "AbilitySystemComponent.h"
#include "Framework/GPPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void UGPSkillCooldownWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindToPlayerASC();
}

void UGPSkillCooldownWidget::NativeDestruct()
{
	UnbindFromPlayerASC();
	Super::NativeDestruct();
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
