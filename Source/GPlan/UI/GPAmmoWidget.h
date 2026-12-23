// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GPAmmoWidget.generated.h"

class UGPWeaponComponent;
class UTextBlock;

/** 只读弹药显示。蓝图负责布局，换 Pawn 时由本地控制器更换观察目标。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPAmmoWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetTargetWeapons(UGPWeaponComponent* Weapons);

protected:
	virtual void NativeDestruct() override;
	/** 当前枪型。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TXT_WeaponName;

	/** 弹匣与备弹，例如 12 / ∞。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TXT_Ammo;

	/** 仅在换弹期间可见。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TXT_Reload;

private:
	UFUNCTION()
	void RefreshAmmo();
	UPROPERTY(Transient)
	TWeakObjectPtr<UGPWeaponComponent> TargetWeapons;
};
