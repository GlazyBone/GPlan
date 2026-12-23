// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GPWaveDirector.generated.h"

class AGPEnemyCharacter;
class ATargetPoint;
class AGPGameMode;
class AGPCampaignDirector;

/** 单波生成配置。按 Waves 数组顺序执行，同一种敌人的属性由其蓝图指定。 */
USTRUCT(BlueprintType)
struct GPLAN_API FGPEnemyWave
{
	GENERATED_BODY()

	/** 本波的正式敌人蓝图类。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave")
	TSubclassOf<AGPEnemyCharacter> EnemyClass;

	/** 本波成功生成的敌人总数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "1"))
	int32 EnemyCount = 2;

	/** 同时存活上限。达到上限时等敌人死亡再补位。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "1"))
	int32 MaxAlive = 2;

	/** 本波第一只敌人出现前的等待时间（秒），0 表示立即开始。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 2.f;

	/** 同一波内相邻两次生成的最短间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "0.05", Units = "s"))
	float SpawnInterval = 1.f;
};

/** 仅放入波次关卡。权威端管理生成和存活名单，胜负仍由 GameMode 决定。 */
UCLASS()
class GPLAN_API AGPWaveDirector : public AActor
{
	GENERATED_BODY()

public:
	AGPWaveDirector();

	/** 战役预检与独立波次共用的配置校验。 */
	static bool ValidateWaves(const UWorld* World, const TArray<FGPEnemyWave>& InWaves,
		const TArray<TObjectPtr<ATargetPoint>>& InPoints, FString* OutReason = nullptr);

	/** 有序波次，可在蓝图默认值或场景实例中编辑。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Waves", meta = (TitleProperty = "EnemyClass"))
	TArray<FGPEnemyWave> Waves;

	/** 关卡中的生成点，按数组顺序轮换。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Waves")
	TArray<TObjectPtr<ATargetPoint>> SpawnPoints;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class AGPGameMode;
	friend class AGPCampaignDirector;
	friend class FGPWaveFlowTest;
	friend class FGPCampaignRetryTest;
	friend class FGPWaveRecoveryTest;
	friend class FGPWaveInvalidTest;
	friend class FGPWeaponCheckpointFlowTest;
	friend class FGPWeaponHitscanCheckpointTest;

	/** 由 GameMode 在权威死亡通知中消费名单。 */
	bool ConsumeEnemyDeath(AActor* Enemy, bool& bOutAllWavesCleared);
	void StopWaves();
	bool ValidateConfiguration() const;
	void StartWave();
	bool HasSpawnSlot(const FGPEnemyWave& Wave) const;
	void TrySpawnEnemy();

	UFUNCTION()
	void HandleEnemyDestroyed(AActor* DestroyedActor);

	FTimerHandle SpawnTimer;
	TSet<TWeakObjectPtr<AActor>> AliveEnemies;
	// 包含已死亡但尚未回收的角色，供区域重试清理。
	TSet<TWeakObjectPtr<AActor>> SpawnedEnemies;
	TWeakObjectPtr<AGPGameMode> GameMode;
	int32 WaveIndex = 0;
	int32 SpawnedCount = 0;
	int32 NextPointIndex = 0;
	int32 ConsecutiveFailures = 0;
	double LastSpawnTime = -1.0;
	bool bRunning = false;
};
