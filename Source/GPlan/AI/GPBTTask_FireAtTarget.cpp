// Copyright GPlan Project. All Rights Reserved.

#include "AI/GPBTTask_FireAtTarget.h"
#include "AI/GPEnemyAIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"

UGPBTTask_FireAtTarget::UGPBTTask_FireAtTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NodeName = TEXT("GP Fire At Target");
}

EBTNodeResult::Type UGPBTTask_FireAtTarget::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Super::ExecuteTask(OwnerComp, NodeMemory);
	AGPEnemyAIController* Controller = Cast<AGPEnemyAIController>(OwnerComp.GetAIOwner());
	return Controller && Controller->TryFireAtTarget() ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}
