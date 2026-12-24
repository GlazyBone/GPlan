//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Combat/GPWeaponRecoilState.h"
#include "GPPlayerController.generated.h"


class UInputMappingContext;
class UInputAction;
class UUserWidget;
class UGPHealthBarWidget;
class UGPAmmoWidget;
class UGPMatchResultWidget;
class AGPGameMode;
class AGPCharacterBase;
class AGPPlayerCharacter;
enum class EGPWeaponType : uint8;
struct FInputActionValue;
struct FGameplayTag;
struct FGPWeaponRecoilSettings;
struct FGPShotImpact;

UCLASS()
class GPLAN_API AGPPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGPPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void OnRep_PlayerState() override;
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 即时命中确认整发成功后排入一次镜头反馈。 */
	void QueueWeaponRecoil(const AGPPlayerCharacter& PlayerCharacter, const FGPWeaponRecoilSettings& Settings);

	/** 本地当前 Pawn 的即时命中结果只在本次调用内交给战斗 HUD。 */
	void ShowShotImpacts(const AGPPlayerCharacter& PlayerCharacter, TConstArrayView<FGPShotImpact> Impacts,
		uint32 StaticSurfaceMask);

	/** 当前 Pawn 的切枪、切镜和退出入口只清反馈，不写旋转。 */
	void ClearWeaponPresentation(const AGPPlayerCharacter& PlayerCharacter);

	virtual void UpdateRotation(float DeltaTime) override;
	virtual EMouseCursor::Type GetMouseCursor() const override;

	/** HUD 和鼠标查询共用当前本地持枪 Pawn 的显示条件。 */
	const AGPPlayerCharacter* GetCombatHUDCharacter() const;

	/** GAS 初始化完成时由玩家 Pawn 调用，确保晚于接管的血条读到有效属性。 */
	void RefreshPlayerHealthBar();

	/** 按当前移动输入闪避。无输入时第一、三人称沿镜头水平后方，俯视角沿角色后方。 */
	FVector GetDodgeDirection() const;

protected:
	void HandlePawnChanged(APawn* InPawn);
	void UpdatePlayerHealthBar(AGPCharacterBase* InCharacter);
	void RebuildSkillBar();

	/** OnMatchEnded 是动态委托，回调必须注册到 UE 反射系统。 */
	UFUNCTION()
	void HandleMatchEnded(bool bWon, int32 FinalKills);
	void ShowMatchResult(bool bWon, int32 FinalKills);
	UFUNCTION()
	void RequestRestart();
	void Input_Restart();

	/** 玩家 HUD 血条 Widget Blueprint 类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UGPHealthBarWidget> PlayerHealthBarClass;

	/** 当前控制器复用的玩家血条实例。 */
	UPROPERTY(Transient)
	TObjectPtr<UGPHealthBarWidget> PlayerHealthBar;

	/** 本地武器与弹药 HUD，旧图可以留空。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UGPAmmoWidget> AmmoWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UGPAmmoWidget> AmmoWidget;

	/** 本地技能栏，内部可放置多个配置不同冷却标签的控件。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UUserWidget> SkillBarClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SkillBar;

	/** 单局结算面板蓝图类。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UGPMatchResultWidget> MatchResultWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UGPMatchResultWidget> MatchResultWidget;

	TWeakObjectPtr<AGPGameMode> BoundGameMode;
	bool bMatchEnded = false;
	bool bRestarting = false;

private:
	void ClearWeaponPresentation();
	bool CanApplyWeaponRecoil(const AGPPlayerCharacter& PlayerCharacter) const;
	FGPWeaponRecoilState WeaponRecoil;

protected:
	//---输入资产配置---//
	/** 输入上下文映射IMC */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** 跳跃IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> JumpAction;

	/** 移动IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> MoveAction;

	/** 视角IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> LookAction;

	/** 瞄准IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> AimAction;

	/** 开火IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> FireAction;

	/** 选择手枪，Digital，默认数字键 1。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> SelectPistolAction = nullptr;

	/** 选择步枪，Digital，默认数字键 2。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> SelectRifleAction = nullptr;

	/** 选择霰弹枪，Digital，默认数字键 3。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> SelectShotgunAction = nullptr;

	/** 滚轮选择武器，Axis1D，正值向后一个槽位轮换，负值向前一个槽位轮换。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> CycleWeaponAction = nullptr;

	/** 手动换弹，Digital，默认 R。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> ReloadAction = nullptr;

	/** 环射输入，每次按下只请求激活一次。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> RadialBurstAction = nullptr;

	/** 闪避输入，每次按下只请求激活一次。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> DodgeAction = nullptr;

	/** 切换相机IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> ToggleCameraAction = nullptr;

	/** 结算后重载当前单机关卡的输入。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> RestartAction = nullptr;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FGPWeaponInputTest;
#endif
	void TryActivatePlayerAbility(const FGameplayTag& AbilityTag);
	AGPPlayerCharacter* GetWeaponInputCharacter() const;
	void Input_SelectPistol();
	void Input_SelectRifle();
	void Input_SelectShotgun();
	void Input_CycleWeapon(const FInputActionValue& Value);
	void Input_Reload();

	//---输入回调函数（触发时自动调用）---//
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump();
	void Input_StopJumping();
	void Input_StartAim();
	void Input_StopAim();
	void Input_StartFire();
	void Input_StopFire();
	void Input_ToggleCamera();
	void Input_RadialBurst();
	void Input_Dodge();

public:
	//根据相机模式切换鼠标光标与输入模式
	void SetTopDownCursorMode(bool bEnable);
};
