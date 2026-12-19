//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Characters/GPCharacterBase.h"
#include "Logging/LogMacros.h"
#include "GPPlayerCharacter.generated.h"



class UGPWeaponComponent;
class UGameplayAbility;
struct FGameplayTag;

//相机模式枚举
UENUM(BlueprintType)
enum class EGPCameraMode : uint8
{
	FirstPerson,
	ThirdPerson,
	TopDown
};

//相机模式配置结构体
USTRUCT(BlueprintType)
struct GPLAN_API FGPCameraModeSettings
{
	GENERATED_BODY()

	/** 弹簧臂起点位置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector SpringArmRelativeLocation = FVector::ZeroVector;

	/** 弹簧臂的长度 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float TargetArmLength = 0.0f;

	/** 弹簧臂末端位置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector SocketOffset = FVector::ZeroVector;

	/** 相机视野角度FOV */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "60.0", ClampMax = "110.0"))
	float FieldOfView = 90.0f;

};

UCLASS()
class GPLAN_API AGPPlayerCharacter : public AGPCharacterBase
{
	GENERATED_BODY()

public:
	AGPPlayerCharacter();

	virtual void Tick(float DeltaTime) override;

	/** 返回CameraBoom **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	/** 返回FollowCamera **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	/** 当前是否处于俯视角 */
	UFUNCTION(BlueprintPure, Category = "Camera")
	FORCEINLINE bool IsTopDownCameraMode() const { return CurrentCameraMode == EGPCameraMode::TopDown; }

	/** 获取当前瞄准状态，供动画蓝图读取 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	FORCEINLINE bool IsAiming() const { return bIsAiming; }

	/** 获取世界瞄准点，俯视角使用鼠标位置射线。 */
	bool GetAimTargetLocation(FVector& OutAimPoint) const;

	/** 切换相机模式 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ToggleCameraMode();

	/** 应用相机模式 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetCameraMode(EGPCameraMode NewMode);

	//设置瞄准状态
	void SetIsAiming(bool bNewIsAiming);

	//武器开火
	void StartWeaponFire();

	//武器停火
	void StopWeaponFire();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	virtual void OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser) override;

	/** 相机弹簧臂 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** 角色相机 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	/** 武器组件  */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UGPWeaponComponent> WeaponComponent;

	/** 玩家初始技能。由权威端在 PlayerState 的 ASC 完成初始化后按类授予一次。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities")
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;

	/** 技能收尾后恢复普通连射的间隔（秒）。环射在同一帧内结束，也要留出停火窗口。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.01"))
	float FireResumeDelay = 0.1f;

	/** 第一人称相机配置 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Modes")
	FGPCameraModeSettings FPCameraSettings;

	/** 第三人称相机配置 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Modes")
	FGPCameraModeSettings TPCameraSettings;

	/** 俯视角相机配置 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Modes")
	FGPCameraModeSettings TDCameraSettings;

	/** 相机过渡时长 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Modes", meta = (ClampMin = "0.0"))
	float CameraTransitionDuration = 0.3f;

	/** 当前相机模式，默认第一人称 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Camera|Modes")
	EGPCameraMode CurrentCameraMode = EGPCameraMode::FirstPerson;

	/** 俯视角中，角色朝鼠标方向转身的速度 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|TopDown", meta = (ClampMin = "0.1"))
	float TopDownAimRotationSpeed = 12.0f;

private:
	void InitializePlayerAbilityActorInfo();
	void BindCombatTags(UAbilitySystemComponent* ASC);
	void HandleCombatTagChanged(FGameplayTag Tag, int32 NewCount);
	void SetWeaponFiring(bool bShouldFire);
	void ResumeWeaponFire();
	TWeakObjectPtr<UAbilitySystemComponent> CombatTagASC;
	FTimerHandle FireResumeTimer;
	bool bFireHeld = false;
	bool bSkillBlocksFire = false;

	/** 闪避时用胶囊作为镜头位置参考，结束后平滑回到颈部。 */
	FVector DodgeViewOffset = FVector::ZeroVector;
	float DodgeViewWeight = 0.f;
	bool bDodgeViewActive = false;

	//获取指定模式的配置
	FGPCameraModeSettings GetCameraSettingsForMode(EGPCameraMode Mode) const;

	//读取当前相机真实参数
	FGPCameraModeSettings GetCurrentCameraSettings() const;

	//应用对应的相机参数
	void ApplyCameraSettings(const FGPCameraModeSettings& Settings);

	//根据相机模式、瞄准状态和射击状态更新角色旋转规则
	void UpdateCharacterRotationMode();

	//更新 PlayerController 的输入模式
	void UpdateControllerInputMode();

	//更新俯视角瞄准时的角色朝向
	void UpdateTopDownAimRotation(float DeltaTime);

	//更新当前的相机过渡
	void UpdateCameraTransition();

	//------状态标记------
	//相机是否正在切换
	bool bIsCameraToggling = false;
	//当前是否处于瞄准状态
	bool bIsAiming = false;
	//当前是否正在射击
	UPROPERTY(Transient)
	bool bIsFiring = false;

	//------相机过渡相关数据------
	//相机过渡开始点的参数
	FGPCameraModeSettings CamTransStartSettings;
	//相机过渡目标点的参数
	FGPCameraModeSettings CamTransTargetSettings;
	//相机过渡开始时间
	float CamTransStartTime = 0.0f;

	//------控制器旋转过渡数据------
	//过渡开始的控制器旋转
	FRotator CamTransStartCtlRot = FRotator::ZeroRotator;
	//过渡目标点的控制器旋转
	FRotator CamTransTargetCtlRot = FRotator::ZeroRotator;

};

