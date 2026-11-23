//Copyright GPlan Project. All Rights Reserved.

#include "GPPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Controller.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"

#include "Combat/GPWeaponComponent.h"
#include "Framework/GPPlayerController.h"
#include "GPlan.h"


AGPPlayerCharacter::AGPPlayerCharacter()
{
	//相机切换与瞄准时都需要每帧更新所以开启帧更新
	PrimaryActorTick.bCanEverTick = true;

	//设置碰撞胶囊体大小
	GetCapsuleComponent()->InitCapsuleSize(38.f, 96.0f);

	//模型仅开启水平方向旋转
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	//配置角色移动组件参数
	GetCharacterMovement()->bOrientRotationToMovement = false; //角色不按移动方向转身
	GetCharacterMovement()->bUseControllerDesiredRotation = false;//角色不朝控制器方向平滑转身
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	//下列参数可在蓝图中修改
	GetCharacterMovement()->JumpZVelocity = 700.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	//设置弹簧臂参数，碰到障碍物时弹簧臂会自动缩短
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f; //弹簧臂长度
	CameraBoom->bUsePawnControlRotation = true; //弹簧臂跟随控制器旋转
	CameraBoom->bDoCollisionTest = true;

	//设置相机参数
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);//相机附着在弹簧臂末端
	FollowCamera->bUsePawnControlRotation = false; //相机不跟随控制器旋转

	//添加武器组件
	WeaponComponent = CreateDefaultSubobject<UGPWeaponComponent>(TEXT("WeaponComponent"));

	//第一人称相机参数设置
	FPCameraSettings.SpringArmRelativeLocation = FVector::ZeroVector;
	FPCameraSettings.TargetArmLength = 0.0f;
	FPCameraSettings.SocketOffset = FVector(0.0f, 0.0f, 13.0f);//相机位于模型眼镜位置
	FPCameraSettings.FieldOfView = 90.0f;
	FPCameraSettings.bOverrideControlRotationPitch = true;//进入第一人称时重置当前的俯仰角
	FPCameraSettings.ControlRotationPitch = 0.0f;

	//第三人称相机参数设置
	TPCameraSettings.SpringArmRelativeLocation = FVector(0.0f, 0.0f, 45.0f);
	TPCameraSettings.TargetArmLength = 280.0f;
	TPCameraSettings.SocketOffset = FVector(0.0f, 50.0f, 15.0f);
	TPCameraSettings.FieldOfView = 75.0f;
	TPCameraSettings.bOverrideControlRotationPitch = false;//不重置当前的俯仰角

	//俯视角相机参数设置
	TDCameraSettings.SpringArmRelativeLocation = FVector::ZeroVector;
	TDCameraSettings.TargetArmLength = 900.0f;
	TDCameraSettings.SocketOffset = FVector::ZeroVector;
	TDCameraSettings.FieldOfView = 90.0f;
	TDCameraSettings.bOverrideControlRotationPitch = true;//进入俯视角时重置当前的俯仰角
	TDCameraSettings.ControlRotationPitch = -60.0f;
}

void AGPPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	//获取当前相机的配置并应用实际的相机组件
	ApplyCameraSettings(GetCameraSettingsForMode(CurrentCameraMode));
	//根据当前模式更新角色旋转规则和控制器输入模式
	UpdateCharacterRotationMode();
	UpdateControllerInputMode();
}

void AGPPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	//只有切换视角期间才计算新的相机参数
	if (bIsCameraToggling)
	{
		UpdateCameraTransition();
	}

	//俯视角在瞄准或射击时，角色朝鼠标方向转身
	if (CurrentCameraMode == EGPCameraMode::TopDown && (bIsAiming || bIsFiring))
	{
		UpdateTopDownAimRotation(DeltaTime);
	}
}

void AGPPlayerCharacter::ToggleCameraMode()
{
	//相机正在切换时直接返回
	if (bIsCameraToggling) { return; }

	switch (CurrentCameraMode)
	{
	case EGPCameraMode::FirstPerson:
		//第一人称切第三人称
		SetCameraMode(EGPCameraMode::ThirdPerson);
		break;

	case EGPCameraMode::ThirdPerson:
		//第三人称切俯视角
		SetCameraMode(EGPCameraMode::TopDown);
		break;

	case EGPCameraMode::TopDown:
		//俯视角切回第一人称
		SetCameraMode(EGPCameraMode::FirstPerson);
		break;

	default:
		SetCameraMode(EGPCameraMode::FirstPerson);
		break;
	}
}

void AGPPlayerCharacter::SetCameraMode(EGPCameraMode NewMode)
{
	//已经处于目标模式时，不重复启动过渡
	if (NewMode == CurrentCameraMode)
	{
		return;
	}

	//储存当前模式
	const EGPCameraMode OldMode = CurrentCameraMode;

	//如果从第一人称切出，立刻显示头部并还原弹簧臂附着
	if (OldMode == EGPCameraMode::FirstPerson)
	{
		GetMesh()->UnHideBoneByName(TEXT("head"));
		CameraBoom->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		CameraBoom->SetRelativeRotation(FRotator::ZeroRotator);
		CameraBoom->SetRelativeScale3D(FVector::OneVector);
	}

	//起点为当前相机的实际参数，终点为目标模式的参数
	CamTransStartSettings = GetCurrentCameraSettings();
	CamTransTargetSettings = GetCameraSettingsForMode(NewMode);

	//获取当前控制器
	AController* OwningController = GetController();

	//目标模式要求覆盖Pitch
	if (OwningController && CamTransTargetSettings.bOverrideControlRotationPitch)
	{
		//获取当前控制器的pitch并把设置好的目标pitch作为过渡终点
		CamTransStartPitch = OwningController->GetControlRotation().Pitch;
		CamTransTargetPitch = CamTransTargetSettings.ControlRotationPitch;
	}

	//更新当前模式
	CurrentCameraMode = NewMode;

	//更新角色旋转规则和控制器输入模式
	UpdateCharacterRotationMode();
	UpdateControllerInputMode();

	//零时长：立即应用，不启动过渡
	if (CameraTransitionDuration <= KINDA_SMALL_NUMBER)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		//如果需要设定Pitch
		if (OwningController && CamTransTargetSettings.bOverrideControlRotationPitch)
		{
			FRotator ControlRotation = OwningController->GetControlRotation();
			ControlRotation.Pitch = FRotator::NormalizeAxis(CamTransTargetPitch);
			OwningController->SetControlRotation(ControlRotation);
		}
		bIsCameraToggling = false;

		return;
	}

	//记录过渡开始时间
	CamTransStartTime = GetWorld()->GetTimeSeconds();
	//打开开关，开始切换相机角度
	bIsCameraToggling = true;
}


bool AGPPlayerCharacter::GetAimTargetLocation(FVector& OutAimPoint) const
{

	APlayerController* PlayerController = Cast<APlayerController>(GetController());

	if (!PlayerController) { return false; }

	//配置射线检测参数，开启复杂碰撞检测并忽略自身
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GPPlayerAimTrace), true);
	QueryParams.AddIgnoredActor(this);


	FVector TraceStart;
	FVector TraceEnd;

	if (CurrentCameraMode == EGPCameraMode::TopDown)
	{
		//俯视角：从当前鼠标位置解算世界射线
		FVector MouseWorldOrigin;
		FVector MouseWorldDirection;

		//获取鼠标射线的世界起点和方向
		if (!PlayerController->DeprojectMousePositionToWorld(MouseWorldOrigin, MouseWorldDirection)) { return false; }
		MouseWorldDirection = MouseWorldDirection.GetSafeNormal();
		
		//鼠标射线方向向量为零时，无法计算有效交点
		if (MouseWorldDirection.IsNearlyZero()) { return false; }

		//直接使用当前武器枪口高度作为水平求交平面，无武器时回退到角色中心上方胸口近似高度。
		float AimPlaneZ = GetActorLocation().Z + 25.0f;
		FVector MuzzleLocation;
		if (WeaponComponent && WeaponComponent->GetCurrentMuzzleLocation(MuzzleLocation))
		{
			AimPlaneZ = MuzzleLocation.Z;
		}

		//鼠标射线接近平行水平面时，无法计算有效交点
		if (FMath::IsNearlyZero(MouseWorldDirection.Z)) { return false; }

		//计算鼠标射线与枪口水平面的交点距离
		const float Distance = (AimPlaneZ - MouseWorldOrigin.Z) / MouseWorldDirection.Z;

		// 交点必须位于射线前方
		if (Distance <= 0.0f) { return false; }

		OutAimPoint = MouseWorldOrigin + MouseWorldDirection * Distance;

		return true;
	}

	//第一人称/第三人称：从玩家视点沿屏幕中心方向Trace
	FRotator ViewRotation;

	PlayerController->GetPlayerViewPoint(TraceStart, ViewRotation);

	TraceEnd = TraceStart + ViewRotation.Vector() * 100000.0f;

	FHitResult HitResult;

	if (GetWorld()->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		OutAimPoint = HitResult.ImpactPoint;
	}
	else
	{
		//准星没有命中物体时，继续沿屏幕中心方向瞄准远处
		OutAimPoint = TraceEnd;
	}

	return true;
}

void AGPPlayerCharacter::StartWeaponFire()
{
	//开启开火标记并更新角色旋转模式
	bIsFiring = true;
	UpdateCharacterRotationMode();

	if (WeaponComponent)
	{
		WeaponComponent->StartFire();
	}
}

void AGPPlayerCharacter::StopWeaponFire()
{
	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
	}

	//关闭开火标记并更新角色旋转模式
	bIsFiring = false;
	UpdateCharacterRotationMode();
}

void AGPPlayerCharacter::SetIsAiming(bool bNewIsAiming)
{
	if (bIsAiming == bNewIsAiming) { return; }

	//改变瞄准状态
	bIsAiming = bNewIsAiming;
	//更新角色旋转模式
	UpdateCharacterRotationMode();
}

FGPCameraModeSettings AGPPlayerCharacter::GetCameraSettingsForMode(EGPCameraMode Mode) const
{
	//返回对应视角相机参数
	switch (Mode)
	{
	case EGPCameraMode::FirstPerson:
		return FPCameraSettings;

	case EGPCameraMode::ThirdPerson:
		return TPCameraSettings;

	case EGPCameraMode::TopDown:
		return TDCameraSettings;

	default:
		return FPCameraSettings;
	}
}

FGPCameraModeSettings AGPPlayerCharacter::GetCurrentCameraSettings() const
{
	FGPCameraModeSettings Settings;

	//获取并返回相机实际参数
	Settings.SpringArmRelativeLocation = CameraBoom->GetRelativeLocation();
	Settings.TargetArmLength = CameraBoom->TargetArmLength;
	Settings.SocketOffset = CameraBoom->SocketOffset;
	Settings.FieldOfView = FollowCamera->FieldOfView;

	return Settings;
}

void AGPPlayerCharacter::ApplyCameraSettings(const FGPCameraModeSettings& Settings)
{
	//应用相机参数
	CameraBoom->SetRelativeLocation(Settings.SpringArmRelativeLocation);
	CameraBoom->TargetArmLength = Settings.TargetArmLength;
	CameraBoom->SocketOffset = Settings.SocketOffset;
	FollowCamera->SetFieldOfView(Settings.FieldOfView);

	if (CurrentCameraMode == EGPCameraMode::FirstPerson)
	{
		//摄像机吸附到颈部骨骼
		CameraBoom->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("neck_01"));
		//设置相机相对位置
		CameraBoom->SetRelativeLocation(Settings.SpringArmRelativeLocation);
		//第一人称隐藏头部
		GetMesh()->HideBoneByName(TEXT("head"), EPhysBodyOp::PBO_None);
	}
	else
	{
		//摄像机吸附到角色根组件
		CameraBoom->AttachToComponent(RootComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		CameraBoom->SetRelativeLocation(Settings.SpringArmRelativeLocation);
	}
}


void AGPPlayerCharacter::UpdateCameraTransition()
{
	//获取当前控制器
	AController* OwningController = GetController();

	//处理过渡期间时长被改为零的情况
	if (CameraTransitionDuration <= KINDA_SMALL_NUMBER)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		//如果需要设定Pitch
		if (OwningController && CamTransTargetSettings.bOverrideControlRotationPitch)
		{
			FRotator ControlRotation = OwningController->GetControlRotation();
			ControlRotation.Pitch = FRotator::NormalizeAxis(CamTransTargetPitch);
			OwningController->SetControlRotation(ControlRotation);
		}
		bIsCameraToggling = false;
		return;
	}
	//从过渡开始到现在经过的时间
	const float ElapsedTime = GetWorld()->GetTimeSeconds() - CamTransStartTime;
	//限制插值范围，防止越界
	const float LinearAlpha = FMath::Clamp(ElapsedTime / CameraTransitionDuration, 0.0f, 1.0f);
	//使用EaseInOut曲线平滑过渡
	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, LinearAlpha, 2.0f);

	//插值计算相机参数
	CameraBoom->SetRelativeLocation(FMath::Lerp(CamTransStartSettings.SpringArmRelativeLocation, CamTransTargetSettings.SpringArmRelativeLocation, Alpha));
	CameraBoom->TargetArmLength = FMath::Lerp(CamTransStartSettings.TargetArmLength, CamTransTargetSettings.TargetArmLength, Alpha);
	CameraBoom->SocketOffset = FMath::Lerp(CamTransStartSettings.SocketOffset, CamTransTargetSettings.SocketOffset, Alpha);
	FollowCamera->SetFieldOfView(FMath::Lerp(CamTransStartSettings.FieldOfView, CamTransTargetSettings.FieldOfView, Alpha));

	//Pitch与相机参数使用同一条过渡曲线
	if (OwningController && CamTransTargetSettings.bOverrideControlRotationPitch)
	{
		FRotator ControlRotation = OwningController->GetControlRotation();

		//计算两个角度之间的最短旋转距离，避免跨越角度边界时绕远路
		const float PitchDelta = FMath::FindDeltaAngleDegrees(CamTransStartPitch, CamTransTargetPitch);
		ControlRotation.Pitch = FRotator::NormalizeAxis(CamTransStartPitch + PitchDelta * Alpha);
		OwningController->SetControlRotation(ControlRotation);

	}

	//过渡完成时，应用最终的相机参数和Pitch
	if (LinearAlpha >= 1.0f)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		if (OwningController && CamTransTargetSettings.bOverrideControlRotationPitch)
		{
			FRotator ControlRotation = OwningController->GetControlRotation();
			ControlRotation.Pitch = FRotator::NormalizeAxis(CamTransTargetPitch);
			OwningController->SetControlRotation(ControlRotation);
		}
		bIsCameraToggling = false;
	}
}

void AGPPlayerCharacter::UpdateCharacterRotationMode()
{
	//角色本体不跟随控制器的Pitch和Roll
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	const bool bShouldFaceAimDirection = bIsAiming || bIsFiring;

	switch (CurrentCameraMode)
	{
	case EGPCameraMode::FirstPerson:

		//第一人称角色始终跟随鼠标方向旋转
		bUseControllerRotationYaw = true;
		GetCharacterMovement()->bOrientRotationToMovement = false;
		GetCharacterMovement()->bUseControllerDesiredRotation = false;

		break;

	case EGPCameraMode::ThirdPerson:

		//第三人称本体不直接跟随控制器 Yaw
		bUseControllerRotationYaw = false;

		//自由移动时朝移动方向转身
		GetCharacterMovement()->bOrientRotationToMovement = !bShouldFaceAimDirection;

		//瞄准或射击时平滑朝控制器的 Yaw 转身
		GetCharacterMovement()->bUseControllerDesiredRotation = bShouldFaceAimDirection;
		break;

	case EGPCameraMode::TopDown:

		//俯视角始终使用自定义鼠标目标旋转逻辑
		bUseControllerRotationYaw = false;

		GetCharacterMovement()->bOrientRotationToMovement = !bShouldFaceAimDirection;

		GetCharacterMovement()->bUseControllerDesiredRotation = false;
		break;

	default:
		break;
	}
}

void AGPPlayerCharacter::UpdateControllerInputMode()
{
	if (AGPPlayerController* PlayerController = Cast<AGPPlayerController>(GetController()))
	{
		PlayerController->SetTopDownCursorMode(IsTopDownCameraMode());
	}
}

void AGPPlayerCharacter::UpdateTopDownAimRotation(float DeltaTime)
{
	FVector AimPoint;

	//鼠标没有有效的世界目标点时，不执行转身
	if (!GetAimTargetLocation(AimPoint)) { return; }

	FVector Direction = AimPoint - GetActorLocation();

	//地面角色只需要水平旋转
	Direction.Z = 0.0f;

	if (Direction.IsNearlyZero())
	{
		return;
	}

	const FRotator TargetRotation(0.0f, Direction.Rotation().Yaw, 0.0f);

	const FRotator CurrentRotation(0.0f, GetActorRotation().Yaw, 0.0f);

	const FRotator NewRotation = FMath::RInterpTo(CurrentRotation, TargetRotation, DeltaTime, TopDownAimRotationSpeed);

	SetActorRotation(NewRotation);
}
