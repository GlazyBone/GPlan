// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Framework/GPCampaignProgress.h"
#include "Framework/GPWaveDirector.h"
#include "GPCampaignDirector.generated.h"

class ATargetPoint;
class ATriggerBox;
class AGPGameMode;
class AGPPlayerCharacter;

/** 一段战斗的入口和生成配置。数组顺序决定推进顺序，AreaId 用于日志和后续检查点。 */
USTRUCT(BlueprintType)
struct GPLAN_API FGPCampaignArea
{
	GENERATED_BODY()

	/** 同一战役内唯一且非空，调整区域顺序时保持不变。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	FName AreaId = NAME_None;

	/** 当前区域等待玩家进入的场景触发盒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	TObjectPtr<ATriggerBox> EntryTrigger = nullptr;

	/** 启用检查点时指定安全复活点。按胶囊中心摆放，箭头为复活朝向。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	TObjectPtr<ATargetPoint> RespawnPoint = nullptr;

	/** 启用剧情解锁时，在正常进入该区域时追加的权限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	FGPCampaignUnlocks UnlocksOnEntry;

	/** 只使用本区域的场景生成点，位置为敌人胶囊中心。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	TArray<TObjectPtr<ATargetPoint>> SpawnPoints;

	/** 复用独立波次关卡的单波配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area", meta = (TitleProperty = "EnemyClass"))
	TArray<FGPEnemyWave> Waves;
};

/** 战役地图放置一个实例。负责区域顺序，波内生成交给 AGPWaveDirector。 */
UCLASS()
class GPLAN_API AGPCampaignDirector : public AActor
{
	GENERATED_BODY()

public:
	AGPCampaignDirector();

	/** 按通关顺序配置。触发盒和生成点只能引用本关卡中的实例。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Campaign", meta = (TitleProperty = "AreaId"))
	TArray<FGPCampaignArea> Areas;

	/** 单人战役死亡后重试。关闭时保留原有的失败结算。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Campaign")
	bool bUseAreaCheckpoints = false;

	/** 死亡至重新接管角色的延时（秒）。0 表示下一帧。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Campaign",
		meta = (EditCondition = "bUseAreaCheckpoints", ClampMin = "0.0", Units = "s"))
	float RespawnDelay = 1.5f;

	/** 从第一人称和闪避开局，按区域解锁其余能力。关闭时保留测试图的完整操作。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Campaign")
	bool bUseStoryUnlocks = false;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class AGPGameMode;
	friend class FGPCampaignFlowTest;
	friend class FGPCampaignRetryTest;
	friend class FGPCampaignFailureTest;
	friend class FGPCampaignInvalidTest;
	friend class FGPWeaponCheckpointFlowTest;
	friend class FGPWeaponHitscanCheckpointTest;
	friend class FGPWeaponCheckpointFailureTest;

	enum class EState : uint8 { Stopped, Waiting, Fighting, Respawning };
	bool ValidateConfiguration() const;
	void WaitForArea();
	/** 只解绑当前等待入口上的重叠与销毁回调。 */
	void UnbindEntry(AActor& Trigger);
	void ReleaseWave();
	/** 正常入区和战斗重试共用，调用前当前区有效且旧波次已释放。 */
	bool StartArea();
	bool BeginRetry(int32 TotalKills);
	bool ResumeRetry();
	void SaveWeaponCheckpoint(AGPPlayerCharacter* Player);
	FGPCampaignCheckpoint Checkpoint;
	bool bRetryFighting = false;
	void StopCampaign();
	/** 仅在 GameMode 计入最后一杀后调用，返回是否为末区。 */
	bool CompleteArea();

	UFUNCTION()
	void HandleEntry(AActor* OverlappedActor, AActor* OtherActor);
	UFUNCTION()
	void HandleTriggerDestroyed(AActor* DestroyedActor);

	TWeakObjectPtr<AGPGameMode> GameMode;
	UPROPERTY(Transient)
	TObjectPtr<AGPWaveDirector> CurrentWave = nullptr;
	int32 AreaIndex = 0;
	EState State = EState::Stopped;
};
