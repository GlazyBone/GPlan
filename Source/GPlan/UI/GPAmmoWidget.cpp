// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPAmmoWidget.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Components/TextBlock.h"

void UGPAmmoWidget::SetTargetWeapons(UGPWeaponComponent* Weapons)
{
	if (UGPWeaponComponent* Previous = TargetWeapons.Get())
	{
		Previous->OnAmmoChanged.RemoveDynamic(this, &UGPAmmoWidget::RefreshAmmo);
	}
	TargetWeapons = Weapons;
	if (Weapons) { Weapons->OnAmmoChanged.AddUniqueDynamic(this, &UGPAmmoWidget::RefreshAmmo); }
	RefreshAmmo();
}

void UGPAmmoWidget::NativeDestruct()
{
	SetTargetWeapons(nullptr);
	Super::NativeDestruct();
}

void UGPAmmoWidget::RefreshAmmo()
{
	const UGPWeaponComponent* Weapons = TargetWeapons.Get();
	int32 Magazine = 0, Reserve = 0;
	bool bInfinite = false;
	const bool bVisible = Weapons && Weapons->GetCurrentAmmo(Magazine, Reserve, bInfinite);
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bVisible) { return; }

	if (TXT_WeaponName)
	{
		FText Name;
		switch (Weapons->GetCurrentWeapon()->GetWeaponType())
		{
		case EGPWeaponType::Pistol: Name = NSLOCTEXT("GPAmmo", "Pistol", "手枪"); break;
		case EGPWeaponType::Rifle: Name = NSLOCTEXT("GPAmmo", "Rifle", "步枪"); break;
		case EGPWeaponType::Shotgun: Name = NSLOCTEXT("GPAmmo", "Shotgun", "霰弹枪"); break;
		}
		TXT_WeaponName->SetText(Name);
	}
	if (TXT_Ammo)
	{
		TXT_Ammo->SetText(FText::FromString(FString::Printf(TEXT("%d / %s"), Magazine,
			bInfinite ? TEXT("∞") : *FString::FromInt(Reserve))));
	}
	if (TXT_Reload)
	{
		TXT_Reload->SetText(NSLOCTEXT("GPAmmo", "Reloading", "换弹中"));
		TXT_Reload->SetVisibility(Weapons->GetReloadState() == EGPReloadState::Reloading
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
