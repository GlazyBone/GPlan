//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "GPPlayerCharacter.generated.h"


class USpringArmComponent;
class UCameraComponent;
class UGPWeaponComponent;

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

	/** 弹簧臂起点相对于角色根组件的位置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector SpringArmRelativeLocation = FVector::ZeroVector;

	/** 相机与弹簧臂起点之间的距离 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.0"))
	float TargetArmLength = 0.0f;

	/** 相机相对于弹簧臂末端的偏移 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector SocketOffset = FVector::ZeroVector;

	/** 相机视野角度FOV */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1.0", ClampMax = "179.0"))
	float FieldOfView = 90.0f;

	/** 是否在进入该模式时平滑调整控制器的Pitch */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	bool bOverrideControlRotationPitch = false;

	/** 进入该模式时的目标俯仰角，仅在启用覆盖时使用 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0", EditCondition = "bOverrideControlRotationPitch"))
	float ControlRotationPitch = -60.0f;
};

UCLASS()
class GPLAN_API AGPPlayerCharacter : public ACharacter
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
	FORCEINLINE bool IsTopDownCameraMode() const { return CurrentCameraMode == EGPCameraMode::TopDown; }

	/** 获取世界瞄准点，俯视角使用鼠标位置射线。 */
	bool GetAimTargetLocation(FVector& OutAimPoint) const;

	/** 切换相机模式 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ToggleCameraMode();

	/** 指定相机模式 */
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

	/** 相机弹簧臂 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** 角色相机 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	/** 武器组件  */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UGPWeaponComponent> WeaponComponent;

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
	bool bIsFiring = false;

	//------相机过渡相关数据------

	//相机过渡开始点的参数
	FGPCameraModeSettings CamTransStartSettings;
	//相机过渡目标点的参数
	FGPCameraModeSettings CamTransTargetSettings;
	//相机过渡开始时间
	float CamTransStartTime = 0.0f;

	//------控制器Pitch过渡数据------

	//当前是否正在过渡控制器的Pitch
	bool bIsBlendingCtlPitch = false;
	//过渡开始的控制器Pitch
	float CamTransStartCtlPitch = 0.0f;
	//过渡目标点的控制器Pitch
	float CamTransTargetCtlPitch = 0.0f;

	//------进入俯视角前保存的Pitch------

	//保存进入俯视角前的Pitch
	float SavedNonTDCtlPitch = 0.0f;
	//当前是否已经保存过进入俯视角前的Pitch
	bool bHasSavedNonTDCtlPitch = false;

};

