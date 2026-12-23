// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "Framework/GPCampaignProgress.h"
#include "Combat/GPWeaponTypes.h"
#include "GPPlayerState.generated.h"

class UAbilitySystemComponent;
class UGPAttributeSet;
class UGPWeaponComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCampaignUnlocksChangedSign, const FGPCampaignUnlocks&);

UCLASS()
class GPLAN_API AGPPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AGPPlayerState();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	UGPAttributeSet* GetAttributeSet() const { return AttributeSet; }
	void PrepareForPawn(APawn* InPawn);
	void NotifyPawnDeath();

	/** 仅由战役启用，重复调用不会清空已获得的权限。 */
	void EnableStoryRestrictions();
	void ApplyCampaignUnlocks(const FGPCampaignUnlocks& Unlocks);
	bool HasStoryRestrictions() const { return bStoryRestricted; }
	bool CanUseRadialBurst() const { return !bStoryRestricted || StoryUnlocks.bRadialBurst; }
	bool CanUseCamera(EGPCameraMode Mode) const;
	void RememberCameraMode(EGPCameraMode Mode) { SavedCameraMode = Mode; }
	EGPCameraMode GetSavedCameraMode() const { return SavedCameraMode; }
	FOnCampaignUnlocksChangedSign OnCampaignUnlocksChanged;

	bool SaveWeaponCheckpoint(const UGPWeaponComponent* Weapons);
	bool RestoreWeaponCheckpoint(UGPWeaponComponent* Weapons) const;
	bool HasWeaponCheckpoint() const { return bHasWeaponCheckpoint; }
	void RecordFirstKeyWeapon(EGPWeaponType Type, const FGPWeaponSlot& Slot);
	void ResetWeaponCheckpoints();

protected:
	/** 技能系统组件 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	/** 属性集 */
	UPROPERTY()
	TObjectPtr<UGPAttributeSet> AttributeSet;

private:
	UPROPERTY(Transient)
	FGPWeaponSnapshot WeaponCheckpoint;
	UPROPERTY(Transient)
	TMap<EGPWeaponType, FGPWeaponSlot> FirstKeyWeapons;
	bool bHasWeaponCheckpoint = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campaign", meta = (AllowPrivateAccess = "true"))
	bool bStoryRestricted = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campaign", meta = (AllowPrivateAccess = "true"))
	FGPCampaignUnlocks StoryUnlocks;

	EGPCameraMode SavedCameraMode = EGPCameraMode::FirstPerson;
	TWeakObjectPtr<APawn> LastAvatarPawn;
	bool bHasAvatarPawn = false;
	bool bLifeEndedByDeath = false;
};
