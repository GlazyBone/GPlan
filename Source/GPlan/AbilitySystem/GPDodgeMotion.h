// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"

namespace GPDodgeMotion
{
	enum class EDirection : uint8 { Forward, Backward, Left, Right };

	/** 只为动画选择最接近的方向，斜向时实际位移仍按原向量执行。 */
	inline EDirection SelectAnimation(const FVector& LocalDirection)
	{
		if (FMath::Abs(LocalDirection.X) >= FMath::Abs(LocalDirection.Y))
		{
			return LocalDirection.X >= 0 ? EDirection::Forward : EDirection::Backward;
		}
		return LocalDirection.Y >= 0 ? EDirection::Right : EDirection::Left;
	}

	/** 无移动输入时后撤。第三人称角色可能仍朝向上次移动方向，后撤以镜头为准。 */
	inline FVector ResolveDirection(const FVector2D& Axes, double ControlYaw, const FVector& ActorForward, bool bTopDown)
	{
		const FVector LocalDirection(Axes.Y, Axes.X, 0.0);
		if (LocalDirection.IsNearlyZero())
		{
			return bTopDown ? -ActorForward.GetSafeNormal2D() : -FRotator(0.0, ControlYaw, 0.0).Vector();
		}
		return FRotator(0.0, ControlYaw, 0.0).RotateVector(LocalDirection).GetSafeNormal2D();
	}

	/** 估算速度倍率曲线在整个动作中的平均值，调形状时尽量保持目标距离。 */
	inline float GetMeanSpeedMultiplier(const UCurveFloat* Curve)
	{
		if (!Curve || Curve->FloatCurve.GetNumKeys() == 0) { return 0.f; }
		constexpr int32 Steps = 64;
		float Sum = 0.f;
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			const float Value = Curve->GetFloatValue(static_cast<float>(Index) / Steps);
			if (!FMath::IsFinite(Value) || Value < 0.f) { return 0.f; }
			Sum += (Index == 0 || Index == Steps) ? Value * 0.5f : Value;
		}
		return FMath::IsFinite(Sum) ? Sum / Steps : 0.f;
	}

	/** ConstantForce 的覆盖模式直接提供速度（cm/s），不累计加速度。 */
	inline float GetSpeed(float Distance, float Duration)
	{
		if (!FMath::IsFinite(Distance) || !FMath::IsFinite(Duration) || Distance <= 0.f || Duration <= 0.f) { return 0.f; }
		const float Speed = Distance / Duration;
		return FMath::IsFinite(Speed) ? Speed : 0.f;
	}
}
