//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "GPGameMode.generated.h"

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
	/** 仅当前玩家 Pawn 的权威死亡可以结束本局。 */
	void NotifyPlayerDied(APawn* PlayerPawn);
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
	//当前已击杀敌人的数量
	int32 EnemiesKilled = 0;
	bool bMatchEnded = false;
	bool bGameWon = false;
	void FinishMatch(bool bWon);


};



