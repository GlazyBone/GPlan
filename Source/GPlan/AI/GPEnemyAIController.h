// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "GPEnemyAIController.generated.h"

class AGPGameMode;
class UAISenseConfig_Sight;

/** 权威端管理视野和追击意图。行为树负责发出导航请求。 */
UCLASS()
class GPLAN_API AGPEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AGPEnemyAIController();

	/** 角色死亡、结算或解除接管时停止本轮 AI，可重复调用。 */
	void StopEnemyAI();

	/** 行为树等待结束后重新检查当前目标，仅实际生成弹丸时返回 true。 */
	bool TryFireAtTarget();

	/** 站定速度上限为 10 cm/s，恢复距离内允许射击。 */
	static bool IsInFiringWindow(float Distance, float StopDistance, float ResumeExtraDistance, float Speed);

	/** 检查射手至枪口及枪口至目标的可见性。 */
	static bool HasClearShot(AActor* Shooter, AActor* Weapon, AActor* Target, const FVector& Muzzle, const FVector& AimPoint);

	/** 首次获取以停止距离为界，已有决策时使用追击状态和恢复距离。 */
	static bool ShouldChaseAtDistance(float Distance, float StopDistance, float ResumeExtraDistance, bool bHasDecision, bool bWasChasing);

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	TWeakObjectPtr<AGPGameMode> BoundGameMode;
	FTimerHandle ChaseTimer;
	bool bAIActive = false;
	bool bHasChaseDecision = false;

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	UFUNCTION()
	void HandleMatchEnded(bool bWon, int32 FinalKills);

	void UpdateChase();
	void ClearTarget();
	void AcquireTarget(AActor* Actor);
	bool IsValidPlayerTarget(AActor* Actor) const;
	bool ValidateBlackboard() const;
};
