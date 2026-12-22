// Copyright GPlan Project. All Rights Reserved.

#include "AbilitySystem/GPDodgeMotion.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPDodgeDirectionTest, "GPlan.Dodge.Direction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPDodgeDirectionTest::RunTest(const FString& Parameters)
{
	const FVector Facing = FVector::RightVector;
	const FVector Left = GPDodgeMotion::ResolveDirection(FVector2D(-1, 0), 0, Facing, true);
	TestTrue(TEXT("横移时忽略反向瞄准"), Left.Equals(-Facing));
	const FVector Idle = GPDodgeMotion::ResolveDirection(FVector2D::ZeroVector, 0, Facing, true);
	TestTrue(TEXT("俯视角无输入时向角色身后闪避"), Idle.Equals(-Facing));
	const FVector CameraBack = GPDodgeMotion::ResolveDirection(FVector2D::ZeroVector, 90, FVector::ForwardVector, false);
	TestTrue(TEXT("第一、三人称无输入时向镜头水平后方闪避"), CameraBack.Equals(-Facing));
	const FVector Forward = GPDodgeMotion::ResolveDirection(FVector2D(0, 1), 90, FVector::ForwardVector, false);
	TestTrue(TEXT("主动前进仍向前闪避"), Forward.Equals(Facing));
	const FVector Diagonal = GPDodgeMotion::ResolveDirection(FVector2D(1, 1), 90, Facing, false);
	TestTrue(TEXT("斜向跟随相机水平旋转并归一化"), Diagonal.Equals(FVector(-1, 1, 0).GetSafeNormal()));
	using namespace GPDodgeMotion;
	TestTrue(TEXT("前闪动作"), SelectAnimation(FVector::ForwardVector) == EDirection::Forward);
	TestTrue(TEXT("后闪动作"), SelectAnimation(-FVector::ForwardVector) == EDirection::Backward);
	TestTrue(TEXT("左闪动作"), SelectAnimation(-FVector::RightVector) == EDirection::Left);
	TestTrue(TEXT("右闪动作"), SelectAnimation(FVector::RightVector) == EDirection::Right);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPDodgeDistanceTest, "GPlan.Dodge.Distance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPDodgeDistanceTest::RunTest(const FString& Parameters)
{
	// 用引擎的恒定根运动源检查 Strength 的单位。只覆盖等长时间步，不模拟场景碰撞。
	const ACharacter* Character = GetDefault<ACharacter>();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!TestNotNull(TEXT("角色移动组件"), Movement)) { return false; }
	constexpr float Duration = 0.35f;
	constexpr float Distance = 450.f;
	constexpr int32 Steps = 21;
	constexpr float StepTime = Duration / Steps;
	FRootMotionSource_ConstantForce Source;
	Source.Duration = Duration;
	Source.AccumulateMode = ERootMotionAccumulateMode::Override;
	Source.Force = FVector::ForwardVector * GPDodgeMotion::GetSpeed(Distance, Duration);
	FVector Total = FVector::ZeroVector;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Source.PrepareRootMotion(StepTime, StepTime, *Character, *Movement);
		Total += Source.RootMotionParams.GetRootMotionTransform().GetTranslation() * StepTime;
	}
	TestTrue(TEXT("0.35 秒水平位移 450 cm"), Total.Equals(FVector(Distance, 0, 0), 0.01));
	TestEqual(TEXT("零时长不能启动位移"), GPDodgeMotion::GetSpeed(Distance, 0.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPDodgeSpeedCurveTest, "GPlan.Dodge.SpeedCurve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPDodgeSpeedCurveTest::RunTest(const FString& Parameters)
{
	UCurveFloat* Curve = NewObject<UCurveFloat>();
	TestEqual(TEXT("未配置时回退匀速"), GPDodgeMotion::GetMeanSpeedMultiplier(nullptr), 0.f);
	TestEqual(TEXT("空曲线回退匀速"), GPDodgeMotion::GetMeanSpeedMultiplier(Curve), 0.f);
	// 面积为 2 的三角形，归一化后在动作中段达到两倍均速。
	for (const FVector2D Key : { FVector2D(0, 0), FVector2D(0.5, 4), FVector2D(1, 0) })
	{
		const FKeyHandle Handle = Curve->FloatCurve.AddKey(Key.X, Key.Y);
		Curve->FloatCurve.SetKeyInterpMode(Handle, RCIM_Linear);
	}
	const float Mean = GPDodgeMotion::GetMeanSpeedMultiplier(Curve);
	if (!TestEqual(TEXT("速度倍率均值"), Mean, 2.f)) { return false; }
	const ACharacter* Character = GetDefault<ACharacter>();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	FRootMotionSource_ConstantForce Source;
	Source.Duration = 1.f;
	Source.Force = FVector::ForwardVector * (GPDodgeMotion::GetSpeed(600.f, Source.Duration) / Mean);
	Source.StrengthOverTime = Curve;
	double Total = 0.0;
	constexpr float Step = 1.f / 60.f;
	for (int32 Index = 0; Index < 60; ++Index)
	{
		Source.PrepareRootMotion(Step, Step, *Character, *Movement);
		Total += Source.RootMotionParams.GetRootMotionTransform().GetTranslation().X * Step;
	}
	TestTrue(TEXT("调速后保留配置距离"), FMath::IsNearlyEqual(Total, 600.0, 0.01));
	Curve->FloatCurve.UpdateOrAddKey(0.5f, -1.f);
	TestEqual(TEXT("负倍率回退匀速"), GPDodgeMotion::GetMeanSpeedMultiplier(Curve), 0.f);
	return true;
}

#endif
