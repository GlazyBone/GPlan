// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/GPWeaponRecoilSettings.h"
#include "Combat/GPWeaponRecoilState.h"
#include "Misc/AutomationTest.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRecoilSamplingTest, "GPlan.Weapon.Recoil.Sampling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRecoilSamplingTest::RunTest(const FString& Parameters)
{
	FGPWeaponRecoilSettings Settings;
	FGPWeaponRecoilState State;
	const auto Check = [this, &State](const TCHAR* Label, double Time, double Pitch, double Yaw)
	{
		TestTrue(Label, State.AdvanceKick(Time).Equals(FVector2D(Pitch, Yaw), 1.e-6));
	};

	// 没有曲线时用固定 4°。瞄准倍率只乘提交瞬间的本发角度。
	Settings.PitchPerShot = 4;
	State.AddShot(Settings, false, 1.0);
	Check(TEXT("空曲线取固定值，水平为零"), 1.1, 4, 0);
	State.AddShot(Settings, true, 1.2);
	Check(TEXT("瞄准固定角度乘 0.75"), 1.3, 3, 0);

	// 首键从第 2 发开始，用 Cycle 外推确认实际取边界值。水平曲线走外部资产。
	State.Reset();
	Settings.PitchByShot.EditorCurveData.AddKey(2, 2);
	Settings.PitchByShot.EditorCurveData.AddKey(3, 6);
	Settings.PitchByShot.EditorCurveData.PostInfinityExtrap = RCCE_Cycle;
	Settings.YawByShot.ExternalCurve = NewObject<UCurveFloat>();
	Settings.YawByShot.ExternalCurve->FloatCurve.AddKey(1, -2);
	Settings.YawByShot.ExternalCurve->FloatCurve.AddKey(3, 4);
	Settings.BurstResetDelay = 0.5f;
	State.AddShot(Settings, false, 2.0);
	Check(TEXT("低于首键，垂直曲线覆盖常量，外部曲线可向左"), 2.1, 2, -2);
	State.AddShot(Settings, false, 2.125);
	Check(TEXT("快速再次点射保留发序，水平在键间插值"), 2.2, 2, 1);
	State.AddShot(Settings, true, 2.25);
	Check(TEXT("两轴按同一瞄准倍率"), 2.3, 4.5, 3);
	State.AddShot(Settings, false, 2.375);
	Check(TEXT("超出末键钳在末值"), 2.45, 6, 4);
	State.AddShot(Settings, false, 2.875);
	Check(TEXT("恰好达到重置间隔，从第 1 发采样"), 3.0, 2, -2);

	FGPWeaponRecoilSettings Invalid;
	Invalid.PitchPerShot = -3;
	Invalid.KickDuration = 0;
	Invalid.RecoveryDelay = std::numeric_limits<float>::infinity();
	Invalid.AimScale = std::numeric_limits<float>::quiet_NaN();
	Invalid.YawByShot.EditorCurveData.AddKey(1, 2);
	State.Reset();
	State.AddShot(Invalid, true, 4.0);
	Check(TEXT("负俯仰、过短时长和非有限倍率按配置约束收敛"), 4.1, 0, 1.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRecoilMotionTest, "GPlan.Weapon.Recoil.Motion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRecoilMotionTest::RunTest(const FString& Parameters)
{
	FGPWeaponRecoilSettings Settings;
	Settings.PitchPerShot = 4;
	Settings.YawByShot.EditorCurveData.AddKey(1, -2);
	Settings.KickDuration = 0.125f;
	Settings.RecoveryDelay = 0.25f;
	Settings.RecoveryDegreesPerSecond = 8;

	// 同帧 2 发，半程再加入 1 发。三笔施加区间独立，累计必须是 (12°, -6°)。
	FGPWeaponRecoilState State;
	State.AddShot(Settings, false, 1);
	State.AddShot(Settings, false, 1);
	TestTrue(TEXT("同帧两发在半程各施加一半"),
		State.AdvanceKick(1.0625).Equals(FVector2D(4, -2)));
	State.AddShot(Settings, false, 1.0625);
	TestTrue(TEXT("第二段有两发末半段与第三发首半段"),
		State.AdvanceKick(1.125).Equals(FVector2D(6, -3)));
	TestTrue(TEXT("第三发尾段完整"), State.AdvanceKick(1.1875).Equals(FVector2D(2, -1)));

	// 模拟相机上限只允许 3°，随后下压 2°。Yaw 向左 2°，向右压过 1°。
	State.Reset();
	State.AddShot(Settings, false, 2);
	State.AdvanceKick(2.125);
	State.RecordAppliedKick(FVector2D(3, -2));
	State.CompensateLook(FVector2D(1, -1));
	TestTrue(TEXT("同方向输入不消耗回正角"), State.AdvanceRecovery(2.25, 0.125).IsZero());
	State.CompensateLook(FVector2D(-2, 3));
	TestTrue(TEXT("不足和过量压枪各按一轴处理，只回收实际剩下的 1°"),
		State.AdvanceRecovery(2.5, 0.25).Equals(FVector2D(-1, 0)));
	TestFalse(TEXT("回到零后停止"), State.HasMotion());

	State.RecordAppliedKick(FVector2D(3, 2));
	State.CompensateLook(FVector2D(-5, -0.5));
	TestTrue(TEXT("过量下压不再回正，正偏航只还未压回的角"),
		State.AdvanceRecovery(3, 0.5).Equals(FVector2D(0, -1.5)));

	const auto Simulate = [&Settings](int32 FPS, bool bReshoot)
	{
		FGPWeaponRecoilState Motion;
		Motion.AddShot(Settings, false, 0);
		FVector2D View = FVector2D::ZeroVector;
		for (int32 Frame = 1; Frame <= FPS; ++Frame)
		{
			const double Now = static_cast<double>(Frame) / FPS;
			if (bReshoot && Frame == FPS / 2) { Motion.AddShot(Settings, false, Now); }
			const FVector2D Kick = Motion.AdvanceKick(Now);
			View += Kick;
			Motion.RecordAppliedKick(Kick);
			View += Motion.AdvanceRecovery(Now, 1.0 / FPS);
		}
		return View;
	};
	TestTrue(TEXT("30 FPS 和 120 FPS 跨越上抬与等待边界后都回零"),
		Simulate(30, false).IsNearlyZero() && Simulate(120, false).IsNearlyZero());
	// 1 秒内两轮共上抬 8°，两个 0.25 秒有效回正窗口各扣 2°。
	TestTrue(TEXT("回正中再开火后两种帧率均剩 4°，水平回零"),
		Simulate(30, true).Equals(FVector2D(4, 0)) && Simulate(120, true).Equals(FVector2D(4, 0)));

	Settings.RecoveryDelay = 0;
	State.Reset();
	State.AddShot(Settings, false, 4);
	State.RecordAppliedKick(State.AdvanceKick(4.1875));
	TestTrue(TEXT("等待虽为零，跨过上抬终点的帧也只回正余下的 0.0625 秒"),
		State.AdvanceRecovery(4.1875, 0.1875).Equals(FVector2D(-0.5, 0.5)));
	return true;
}

#endif
