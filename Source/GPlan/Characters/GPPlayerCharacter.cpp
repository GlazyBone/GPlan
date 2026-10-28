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
	//开启每帧Tick
	PrimaryActorTick.bCanEverTick = true;

	//设置碰撞胶囊体大小
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	//默认为第一人称角色朝向不跟控制器
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	//配置角色移动组件参数
	GetCharacterMovement()->bOrientRotationToMovement = false; //角色不按输入方向旋转
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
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
	FPCameraSettings.SpringArmRelativeLocation = FVector(15.0f, 6.0f, 73.0f);
	FPCameraSettings.TargetArmLength = 0.0f;
	FPCameraSettings.SocketOffset = FVector::ZeroVector;
	FPCameraSettings.FieldOfView = 90.0f;
	FPCameraSettings.bOverrideControlRotationPitch = false;//不重置当前的俯仰角

	//第三人称相机参数设置
	TPCameraSettings.SpringArmRelativeLocation = FVector::ZeroVector;
	TPCameraSettings.TargetArmLength = 400.0f;
	TPCameraSettings.SocketOffset = FVector::ZeroVector;
	TPCameraSettings.FieldOfView = 90.0f;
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

	//应用当前默认相机参数
	ApplyCameraSettings(GetCameraSettingsForMode(CurrentCameraMode));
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

	//俯视角在瞄准或射击时，角色朝鼠标世界目标点转身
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
	if (!GetWorld())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 无法切换模式"), *GetName());
		return;
	}

	//已经处于目标模式时，不重复启动过渡
	if (NewMode == CurrentCameraMode)
	{
		return;
	}

	//储存当前模式
	const EGPCameraMode OldMode = CurrentCameraMode;

	//从当前相机的实际参数开始移动
	CamTransStartSettings = GetCurrentCameraSettings();
	CamTransTargetSettings = GetCameraSettingsForMode(NewMode);

	//获取当前控制器
	AController* OwningController = GetController();

	//关闭俯仰角过渡标记
	bIsBlendingCtlPitch = false;

	if (OwningController)
	{
		CamTransStartCtlPitch = OwningController->GetControlRotation().Pitch;

		CamTransTargetCtlPitch = CamTransStartCtlPitch;

		//进入俯视角之前保存原始Pitch
		if (NewMode == EGPCameraMode::TopDown && OldMode != EGPCameraMode::TopDown)
		{
			SavedNonTDCtlPitch = CamTransStartCtlPitch;
			bHasSavedNonTDCtlPitch = true;
		}

		//目标模式明确要求覆盖Pitch
		if (CamTransTargetSettings.bOverrideControlRotationPitch)
		{
			CamTransTargetCtlPitch = CamTransTargetSettings.ControlRotationPitch;

			bIsBlendingCtlPitch = true;
		}
		//离开俯视角时恢复之前保存的Pitch
		else if (OldMode == EGPCameraMode::TopDown && NewMode != EGPCameraMode::TopDown && bHasSavedNonTDCtlPitch)
		{
			CamTransTargetCtlPitch = SavedNonTDCtlPitch;
			bIsBlendingCtlPitch = true;
		}
	}

	CurrentCameraMode = NewMode;

	UpdateCharacterRotationMode();
	UpdateControllerInputMode();

	// 零时长：立即应用，不启动过渡
	if (CameraTransitionDuration <= KINDA_SMALL_NUMBER)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		if (bIsBlendingCtlPitch && OwningController)
		{
			FRotator ControlRotation = OwningController->GetControlRotation();
			ControlRotation.Pitch = CamTransTargetCtlPitch;
			OwningController->SetControlRotation(ControlRotation);
		}

		bIsBlendingCtlPitch = false;
		bIsCameraToggling = false;

		if (CurrentCameraMode != EGPCameraMode::TopDown)
		{
			bHasSavedNonTDCtlPitch = false;
		}

		return;
	}

	CamTransStartTime = GetWorld()->GetTimeSeconds();
	bIsCameraToggling = true;
}

bool AGPPlayerCharacter::GetAimTargetLocation(FVector& OutAimPoint) const
{
	UWorld* World = GetWorld();

	APlayerController* PlayerController = Cast<APlayerController>(GetController());

	if (!World || !PlayerController) { return false; }

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GPPlayerAimTrace), true);

	// 避免射线首先命中玩家自己的角色
	QueryParams.AddIgnoredActor(this);

	FVector TraceStart;
	FVector TraceEnd;

	if (CurrentCameraMode == EGPCameraMode::TopDown)
	{
		// 俯视角：从当前鼠标位置解算世界射线
		FVector MouseWorldOrigin;
		FVector MouseWorldDirection;

		if (!PlayerController->DeprojectMousePositionToWorld(MouseWorldOrigin, MouseWorldDirection)) { return false; }

		TraceStart = MouseWorldOrigin;

		TraceEnd = MouseWorldOrigin + MouseWorldDirection.GetSafeNormal() * 100000.0f;

		FHitResult HitResult;

		// 俯视角需要真正命中世界中的位置，例如地面、敌人或墙壁
		if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
		{
			OutAimPoint = HitResult.ImpactPoint;
			return true;
		}

		// 没有命中有效世界目标时，不用远处的虚假位置瞄准
		return false;
	}

	// 第一人称 / 第三人称：从玩家视点沿屏幕中心方向 Trace
	FRotator ViewRotation;

	PlayerController->GetPlayerViewPoint(TraceStart, ViewRotation);

	TraceEnd = TraceStart + ViewRotation.Vector() * 100000.0f;

	FHitResult HitResult;

	if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		OutAimPoint = HitResult.ImpactPoint;
	}
	else
	{
		// 准星没有命中物体时，继续沿屏幕中心方向瞄准远处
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
	//相机移动到指定位置，直接应用相机参数
	CameraBoom->SetRelativeLocation(Settings.SpringArmRelativeLocation);
	CameraBoom->TargetArmLength = Settings.TargetArmLength;
	CameraBoom->SocketOffset = Settings.SocketOffset;
	FollowCamera->SetFieldOfView(Settings.FieldOfView);
}


void AGPPlayerCharacter::UpdateCameraTransition()
{

	UWorld* World = GetWorld();

	if (!World || !CameraBoom || !FollowCamera)
	{
		bIsCameraToggling = false;
		bIsBlendingCtlPitch = false;
		return;
	}

	// 处理过渡期间时长被改为零的情况
	if (CameraTransitionDuration <= KINDA_SMALL_NUMBER)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		if (bIsBlendingCtlPitch)
		{
			if (AController* OwningController = GetController())
			{
				FRotator ControlRotation = OwningController->GetControlRotation();

				ControlRotation.Pitch = CamTransTargetCtlPitch;
				OwningController->SetControlRotation(ControlRotation);
			}
		}

		bIsBlendingCtlPitch = false;
		bIsCameraToggling = false;

		if (CurrentCameraMode != EGPCameraMode::TopDown)
		{
			bHasSavedNonTDCtlPitch = false;
		}

		return;
	}

	const float ElapsedTime = World->GetTimeSeconds() - CamTransStartTime;

	const float LinearAlpha = FMath::Clamp(ElapsedTime / CameraTransitionDuration, 0.0f, 1.0f);

	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, LinearAlpha, 2.0f);

	CameraBoom->SetRelativeLocation(
		FMath::Lerp(CamTransStartSettings.SpringArmRelativeLocation, CamTransTargetSettings.SpringArmRelativeLocation, Alpha));

	CameraBoom->TargetArmLength = FMath::Lerp(CamTransStartSettings.TargetArmLength, CamTransTargetSettings.TargetArmLength, Alpha);

	CameraBoom->SocketOffset = FMath::Lerp(CamTransStartSettings.SocketOffset, CamTransTargetSettings.SocketOffset, Alpha);

	FollowCamera->SetFieldOfView(
		FMath::Lerp(CamTransStartSettings.FieldOfView, CamTransTargetSettings.FieldOfView, Alpha));

	// Pitch 与相机参数使用同一条过渡曲线
	if (bIsBlendingCtlPitch)
	{
		if (AController* OwningController = GetController())
		{
			FRotator ControlRotation = OwningController->GetControlRotation();

			ControlRotation.Pitch = FMath::Lerp(CamTransStartCtlPitch, CamTransTargetCtlPitch, Alpha);

			OwningController->SetControlRotation(ControlRotation);
		}
		else
		{
			bIsBlendingCtlPitch = false;
		}
	}

	if (LinearAlpha >= 1.0f)
	{
		ApplyCameraSettings(CamTransTargetSettings);

		if (bIsBlendingCtlPitch)
		{
			if (AController* OwningController = GetController())
			{
				FRotator ControlRotation = OwningController->GetControlRotation();

				ControlRotation.Pitch = CamTransTargetCtlPitch;
				OwningController->SetControlRotation(ControlRotation);
			}
		}

		bIsBlendingCtlPitch = false;
		bIsCameraToggling = false;

		// 离开俯视角后，原有 Pitch 已恢复，可以清理保存值
		if (CurrentCameraMode != EGPCameraMode::TopDown)
		{
			bHasSavedNonTDCtlPitch = false;
		}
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

		// 第一人称始终朝控制器的水平瞄准方向
		bUseControllerRotationYaw = true;

		GetCharacterMovement()->bOrientRotationToMovement = false;
		GetCharacterMovement()->bUseControllerDesiredRotation = false;
		break;

	case EGPCameraMode::ThirdPerson:

		// 第三人称本体不直接跟随控制器 Yaw
		bUseControllerRotationYaw = false;

		// 自由移动时朝移动方向转身
		GetCharacterMovement()->bOrientRotationToMovement =
			!bShouldFaceAimDirection;

		// 瞄准或射击时平滑朝控制器的 Yaw 转身
		GetCharacterMovement()->bUseControllerDesiredRotation =
			bShouldFaceAimDirection;
		break;

	case EGPCameraMode::TopDown:

		// 俯视角始终使用自定义鼠标目标旋转逻辑
		bUseControllerRotationYaw = false;

		GetCharacterMovement()->bOrientRotationToMovement =
			!bShouldFaceAimDirection;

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
		PlayerController->SetTopDownCursorMode(CurrentCameraMode == EGPCameraMode::TopDown);
	}
}

void AGPPlayerCharacter::UpdateTopDownAimRotation(float DeltaTime)
{
	FVector AimPoint;

	// 鼠标没有有效的世界目标点时，不执行转身
	if (!GetAimTargetLocation(AimPoint)) { return; }

	FVector Direction = AimPoint - GetActorLocation();

	// 地面角色只需要水平旋转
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
