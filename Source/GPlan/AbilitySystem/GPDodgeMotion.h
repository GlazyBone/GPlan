// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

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

	/** 第三人称自由转身时角色朝向可能仍是上次移动方向，静止冲刺跟随镜头。 */
	inline FVector ResolveDirection(const FVector2D& Axes, double ControlYaw, const FVector& ActorForward, bool bTopDown)
	{
		const FVector LocalDirection(Axes.Y, Axes.X, 0.0);
		if (LocalDirection.IsNearlyZero())
		{
			return bTopDown ? ActorForward.GetSafeNormal2D() : FRotator(0.0, ControlYaw, 0.0).Vector();
		}
		return FRotator(0.0, ControlYaw, 0.0).RotateVector(LocalDirection).GetSafeNormal2D();
	}

	/** ConstantForce 的覆盖模式直接提供速度（cm/s），不累计加速度。 */
	inline float GetSpeed(float Distance, float Duration)
	{
		if (!FMath::IsFinite(Distance) || !FMath::IsFinite(Duration) || Distance <= 0.f || Duration <= 0.f) { return 0.f; }
		const float Speed = Distance / Duration;
		return FMath::IsFinite(Speed) ? Speed : 0.f;
	}
}
