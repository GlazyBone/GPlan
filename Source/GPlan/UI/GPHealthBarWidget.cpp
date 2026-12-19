// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPHealthBarWidget.h"
#include "Characters/GPCharacterBase.h"

void UGPHealthBarWidget::SetTargetCharacter(AGPCharacterBase* InCharacter)
{
	if (TargetCharacter.Get() != InCharacter)
	{
		UnbindTarget();
		TargetCharacter = InCharacter;
		if (InCharacter)
		{
			InCharacter->OnHPChanged.AddUniqueDynamic(this, &UGPHealthBarWidget::HandleHPChanged);
			InCharacter->OnEndPlay.AddDynamic(this, &UGPHealthBarWidget::HandleTargetEndPlay);
		}
	}
	SetVisibility(InCharacter ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	RefreshHealth();
}

void UGPHealthBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (AGPCharacterBase* Character = TargetCharacter.Get())
	{
		Character->OnHPChanged.AddUniqueDynamic(this, &UGPHealthBarWidget::HandleHPChanged);
		Character->OnEndPlay.AddUniqueDynamic(this, &UGPHealthBarWidget::HandleTargetEndPlay);
	}
	else
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
	RefreshHealth();
}

void UGPHealthBarWidget::NativeDestruct()
{
	UnbindTarget();
	Super::NativeDestruct();
}

void UGPHealthBarWidget::HandleHPChanged(float CurrentHP, float MaxHP, float HPDelta)
{
	RefreshHealth();
}

void UGPHealthBarWidget::HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	TargetCharacter.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
	RefreshHealth();
}

void UGPHealthBarWidget::UnbindTarget()
{
	if (AGPCharacterBase* Character = TargetCharacter.Get())
	{
		Character->OnHPChanged.RemoveDynamic(this, &UGPHealthBarWidget::HandleHPChanged);
		Character->OnEndPlay.RemoveDynamic(this, &UGPHealthBarWidget::HandleTargetEndPlay);
	}
}

void UGPHealthBarWidget::RefreshHealth()
{
	const AGPCharacterBase* Character = TargetCharacter.Get();
	const float HP = Character ? Character->GetHP() : 0.0f;
	const float MaxHP = Character ? Character->GetMaxHP() : 0.0f;
	const float Percent = MaxHP > 0.0f ? FMath::Clamp(HP / MaxHP, 0.0f, 1.0f) : 0.0f;
	OnHealthUpdated(HP, MaxHP, Percent);
}
