// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GPBTTask_FireAtTarget.generated.h"

/** 向当前目标尝试单发。间隔由树上的 Wait 控制，节点不保存任何敌人实例状态。 */
UCLASS(meta = (DisplayName = "GP Fire At Target"))
class GPLAN_API UGPBTTask_FireAtTarget : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UGPBTTask_FireAtTarget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};
