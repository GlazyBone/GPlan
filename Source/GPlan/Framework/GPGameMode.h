//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "GPGameMode.generated.h"

class AGPWaveDirector;
class APlayerController;
class AGPCampaignDirector;

enum class EGPCampaignFlowMode : uint8
{
	Legacy,
	Waves,
	Campaign
};

//声明动态委托
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGameWon);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMatchEndedSign, bool, bWon, int32, FinalKills);


UCLASS(minimalapi)
class AGPGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AGPGameMode();


public:

	/** 接收敌人死亡通知 */
	void NotifyEnemyKilled(AActor* EnemyActor);
	/** 首个导演注册后，本局始终使用波次结算。 */
	bool RegisterWaveDirector(AGPWaveDirector* Director);
	bool RegisterCampaignDirector(AGPCampaignDirector* Director);
	void NotifyWaveDirectorEnded(AGPWaveDirector* Director);
	/** 仅当前玩家 Pawn 的权威死亡可以结束本局。 */
	void NotifyPlayerDied(APawn* PlayerPawn);
	/** 按发射者查询战役敌弹归属，玩家弹丸由重试时的旧 Pawn 识别。 */
	AGPCampaignDirector* GetEnemyProjectileCampaign(const APawn* Source) const;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	bool UsesStoryUnlocks() const;
	bool UsesWeaponCheckpoints() const;
	bool IsSpawningWeaponRestorePawn() const { return bSpawningWeaponRestorePawn; }
	bool IsMatchEnded() const { return bMatchEnded; }
	int32 GetFinalKills() const { return EnemiesKilled; }
	void GetMatchResult(bool& bOutWon, int32& OutFinalKills) const;

	/** 当前击杀数量 */
	int32 GetEnemiesKilled() const { return EnemiesKilled; }

	/** 游戏胜利动态委托 */
	UPROPERTY(BlueprintAssignable, Category = "Flow")
    FOnGameWon OnGameWon;

	/** 胜负统一结果，仅在首次有效终局事件时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Flow")
	FOnMatchEndedSign OnMatchEnded;

	/** 过关需要的击杀数量 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flow")
    int32 KillsToWin = 5;   

private:
	friend class AGPCampaignDirector;
	void ReleaseCampaignWave(AGPWaveDirector* Director);
	//当前已击杀敌人的数量
	int32 EnemiesKilled = 0;
	bool bMatchEnded = false;
	bool bGameWon = false;
	EGPCampaignFlowMode FlowMode = EGPCampaignFlowMode::Legacy;
	TWeakObjectPtr<AGPWaveDirector> WaveDirector;
	TWeakObjectPtr<AGPCampaignDirector> CampaignDirector;
	void FinishMatch(bool bWon);
	void CompletePlayerRetry();
	void CancelPlayerRetry();
	FTimerHandle RetryTimer;
	TWeakObjectPtr<APlayerController> RetryController;
	TWeakObjectPtr<APawn> RetryPawn;
	TWeakObjectPtr<AGPCampaignDirector> RetryDirector;
	bool bRetryPending = false;
	bool bSpawningWeaponRestorePawn = false;


};



