//Copyright GPlan Project. All Rights Reserved.


#include "GPPlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "GameFramework/Character.h"
#include "Engine/LocalPlayer.h"
#include "Characters/GPPlayerCharacter.h"

AGPPlayerController::AGPPlayerController()
{

}

void AGPPlayerController::BeginPlay()
{
	Super::BeginPlay();

	//添加输入上下文映射
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext)
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

void AGPPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	//绑定按键操作
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
	{
		//跳跃
		if (JumpAction)
		{
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_Jump);
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopJumping);
		}
		//移动
		if (MoveAction)
		{
			EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AGPPlayerController::Input_Move);
		}
		//转视角
		if (LookAction)
		{
			EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AGPPlayerController::Input_Look);
		}
		//瞄准
		if (AimAction)
		{
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_StartAim);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopAim);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Canceled, this, &AGPPlayerController::Input_StopAim);
		}
		//开火
		if (FireAction)
		{
			//按下开火键
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_StartFire);

			//松开开火键
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopFire);

			//输入取消时也停止开火
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Canceled, this, &AGPPlayerController::Input_StopFire);
		}
		//切换相机
		if (ToggleCameraAction)
		{
			EnhancedInputComponent->BindAction(ToggleCameraAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_ToggleCamera);
		}
	}

}

void AGPPlayerController::Input_Move(const FInputActionValue& Value)
{
	//输入Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	if (APawn* ControlledPawn = GetPawn())
	{
		//找出前方方向
		const FRotator Rotation = ControlledPawn->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		//获取前方向vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		//获取右方向vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		//增加移动输入
		ControlledPawn->AddMovementInput(ForwardDirection, MovementVector.Y);
		ControlledPawn->AddMovementInput(RightDirection, MovementVector.X);
	}
}

void AGPPlayerController::Input_Look(const FInputActionValue& Value)
{
	if (const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		if (PlayerCharacter->IsTopDownCameraMode()) { return; }
	}

	//输入Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	//增加Yaw和Pitch控制视角
	AddYawInput(LookAxisVector.X);
	AddPitchInput(LookAxisVector.Y);

}

void AGPPlayerController::Input_Jump()
{
	if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
	{
		ControlledCharacter->Jump();
	}
}

void AGPPlayerController::Input_StopJumping()
{
	if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
	{
		ControlledCharacter->StopJumping();
	}
}

void AGPPlayerController::Input_StartAim()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->SetIsAiming(true);
	}
}

void AGPPlayerController::Input_StopAim()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->SetIsAiming(false);
	}
}

void AGPPlayerController::Input_StartFire()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->StartWeaponFire();
	}
}

void AGPPlayerController::Input_StopFire()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->StopWeaponFire();
	}
}

void AGPPlayerController::Input_ToggleCamera()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->ToggleCameraMode();
	}
}

void AGPPlayerController::SetTopDownCursorMode(bool bEnable)
{
	bShowMouseCursor = bEnable;

	if (bEnable)
	{
		// 俯视角需要可见、可移动的鼠标指针
		FInputModeGameAndUI InputMode;

		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

		SetInputMode(InputMode);
	}
	else
	{
		// 第一、第三人称继续使用常规游戏输入
		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);
	}
}
