//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/GPWeaponTypes.h"
#include "GPWeaponComponent.generated.h"

class AGPWeaponBase;
class AGPPlayerCharacter;
struct FGameplayTag;
class AGPGameMode;

/** 仅在成功装备后提供新武器，监听者可从 CurrentWeapon 读取初始状态。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWeaponChangedSign, AGPWeaponBase*, NewWeapon);

/** 当前武器、弹量或换弹状态变化后，通知监听者重新读取组件。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAmmoChangedSign);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class GPLAN_API UGPWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UGPWeaponComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

	/** 默认武器蓝图类 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
    TSubclassOf<AGPWeaponBase> DefaultWeaponClass;

    /** 玩家开局额外持有的枪，只入槽不装备。正式开局留空，测试角色可配多枪。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
    TArray<TSubclassOf<AGPWeaponBase>> AdditionalStartupWeapons;

    /** 角色骨骼上的武器挂点 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
    FName AttachSocketName = TEXT("weapon_r_socket");

    /** 当前装备的武器（运行时状态，只读可见） */
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Weapon")
    TObjectPtr<AGPWeaponBase> CurrentWeapon;

	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponChangedSign OnWeaponChanged;

	/** 玩家弹药规则开关。旧测试角色和敌人保持关闭。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo")
	bool bUsePlayerAmmo = false;

	/** 仅玩家普通射击使用即时命中。关闭时保留实体枪弹路径。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan")
	bool bUsePlayerHitscan = false;

	/** 在开发测试中短暂显示瞄准、枪口遮挡和实际射线。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan", meta = (EditCondition = "bUsePlayerHitscan"))
	bool bDebugHitscan = false;

	UPROPERTY(BlueprintAssignable, Category = "Weapon|Ammo")
	FOnAmmoChangedSign OnAmmoChanged;

	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	bool UsesPlayerAmmo() const { return bUsePlayerAmmo; }

	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	EGPReloadState GetReloadState() const { return ReloadState; }

	/** 无当前槽位时返回 false。手枪的无限备弹由枪型表示。 */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	bool GetCurrentAmmo(int32& OutMagazine, int32& OutReserve, bool& bOutInfinite) const;

	/** 返回 true 仅表示已立即启动计时并广播。等待解禁或拒绝请求时返回 false。 */
	bool RequestReload();
	void HandleReloadBlockChanged(bool bBlocked);
	void ResumePendingReload();
	void CancelReload(bool bNotify = true);
	bool CanFireCurrent() const;
	/** 普通玩家射击。即时命中先扣弹再结算，实体弹丸生成成功后扣弹。 */
	bool FirePlayerShot(AGPWeaponBase* Weapon);

    //—— 对外接口（Character 转发到这里）——
    void StartFire();
    void StopFire();

    /** 释放本组件生成的武器，可重复调用。 */
    void ReleaseWeapon();

	/** 清除手中武器与持有记录，可在死亡和退出时重复调用。 */
	void ClearWeapons();

	/** 玩家持有查询。敌人继续使用单枪。 */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool HasWeapon(EGPWeaponType Type) const;

	/** 首次实际拾取关键枪时调用，默认授予与恢复不走此入口。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Weapon")
	bool GiveKeyWeapon(TSubclassOf<AGPWeaponBase> WeaponClass);

	/** 只导出数据。仅开启玩家弹药且具有权威时有效。 */
	bool ExportWeaponSnapshot(FGPWeaponSnapshot& OutSnapshot) const;
	/** 新 Pawn 接管后调用。失败保留原状态。 */
	bool RestoreWeaponSnapshot(const FGPWeaponSnapshot& Snapshot);

	/** 权威端按类默认对象的枪型授予玩家，只入槽，不装备。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Weapon")
	bool GiveWeapon(TSubclassOf<AGPWeaponBase> WeaponClass);

	/** 权威端挂接成功后才替换当前枪。失败时保持原枪和射击状态。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Weapon")
	bool TryEquipWeapon(EGPWeaponType Type);

	/** 按手枪、步枪、霰弹枪顺序循环，单枪时返回 false。 */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool FindCycleTarget(bool bForward, EGPWeaponType& OutType) const;

    /** 获取当前武器枪口位置，无武器时返回 false */
    bool GetCurrentMuzzleLocation(FVector& OutMuzzleLocation) const;

    /** 给外部（UI/调试）读当前武器 */
    FORCEINLINE AGPWeaponBase* GetCurrentWeapon() const { return CurrentWeapon; }

protected:

    /** 生成并装备默认武器 */
    void EquipDefaultWeapon();

private:
	/** 生成并挂接候选枪，调用方负责处理旧枪。 */
	AGPWeaponBase* SpawnAttachedWeapon(TSubclassOf<AGPWeaponBase> WeaponClass);
	void NotifyWeaponEquipped();

	bool IsPlayerOwner() const;

	void BeginReload();
	void FinishReload();
	bool CanUsePlayerWeapon() const;
	/**
	 * 玩家射击已经成立时调用一次。按开火时的枪型和类扣弹，末发处理停火与换弹。
	 * 实体弹丸在生成时已播放表现，只有即时命中需要在这里补播。广播可能让玩家同步切枪。
	 */
	void RecordPlayerShot(AGPWeaponBase& Weapon, EGPWeaponType Type, TSubclassOf<AGPWeaponBase> WeaponClass, bool bPlayEffects);
	/**
	 * FirePlayerShot 已确认权威、当前武器和开火条件。这里完成瞄准查询、扣弹和 GAS 伤害投递。
	 * 返回值表示这一发是否成功射出。打空、撞墙或目标无敌都算成功，调用方不能再扣弹。
	 */
	bool FireHitscan(AGPPlayerCharacter& Player, AGPWeaponBase& Weapon);
	bool CanReloadCurrent() const;
	void NotifyAmmoChanged();
	UFUNCTION()
	void HandleMatchEnded(bool bWon, int32 FinalKills);
	TWeakObjectPtr<AGPGameMode> BoundGameMode;

	UPROPERTY(Transient)
	EGPReloadState ReloadState = EGPReloadState::Idle;
	TWeakObjectPtr<AGPWeaponBase> ReloadWeapon;
	FTimerHandle ReloadTimerHandle;

    /** 玩家已持有的枪。当前枪型由 CurrentWeapon 提供，敌人不使用多枪槽。 */
    UPROPERTY(Transient)
    TMap<EGPWeaponType, FGPWeaponSlot> OwnedWeapons;
};
