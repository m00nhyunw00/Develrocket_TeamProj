#include "AI/Services/Monster/BTService_MonsterSkillCooltime.h"

#include "AI/Tasks/Monster/BTTask_MonsterSkill.h"
#include "AI/Tasks/Monster/BTTask_MonsterAttack.h"
#include "AI/Tasks/Monster/BTTask_VampireHunterCombatMove.h"
#include "AI/AIControler/Monster/TBMonsterAIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "Engine/World.h"

namespace
{
	constexpr double BranchRequestRetrySeconds = 0.6;
}

UBTService_MonsterSkillCooltime::UBTService_MonsterSkillCooltime()
{
	NodeName = TEXT("TB Monster Skill Cooltime");
	bCreateNodeInstance = true;
	Interval = 0.2f;
	RandomDeviation = 0.0f;
	bNotifyTick = true;
	bNotifyCeaseRelevant = true;
}

void UBTService_MonsterSkillCooltime::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
	UpdateCombatDuringPursuit(OwnerComp);
}

void UBTService_MonsterSkillCooltime::UpdateCombatDuringPursuit(UBehaviorTreeComponent& OwnerComp)
{
	const UBTNode* ActiveNode = OwnerComp.GetActiveNode();
	const UBTComposite_Selector* Selector = Cast<UBTComposite_Selector>(GetParentNode());
	const auto* MoveNode = Cast<UBTTask_MoveTo>(ActiveNode);
	const bool bIsHunterMoving = ActiveNode && ActiveNode->IsA<UBTTask_VampireHunterCombatMove>();
	const bool bIsPursuing = bIsHunterMoving || MoveNode;
	if (!Selector || !bIsPursuing || ActiveNode->GetParentNode() != Selector)
	{
		RequestedChildIndex = INDEX_NONE;
		return;
	}

	for (int32 Index = 0; Index < Selector->GetChildrenNum(); ++Index)
	{
		const UBTNode* Child = Selector->GetChildNode(Index);
		if (Child == ActiveNode || (Child && Child->GetExecutionIndex() >= ActiveNode->GetExecutionIndex()))
		{
			break;
		}

		const UBTTask_MonsterSkill* SkillTask = Cast<UBTTask_MonsterSkill>(Child);
		const UBTTask_MonsterAttack* AttackTask = Cast<UBTTask_MonsterAttack>(Child);
		bool bNeedsSkillTask = false;
		if (SkillTask && bIsHunterMoving)
		{
			using EResult = UBTTask_MonsterSkill::EMovingSkillResult;
			const EResult Result = SkillTask->TryUseSkillDuringHunterMovement(OwnerComp);
			if (Result == EResult::Activated)
			{
				RequestedChildIndex = INDEX_NONE;
				return;
			}
			bNeedsSkillTask = Result == EResult::RequiresTask;
		}
		else if (SkillTask)
		{
			bNeedsSkillTask = SkillTask->HasUsableSkill(OwnerComp);
		}

		if (bNeedsSkillTask || (AttackTask && AttackTask->HasUsableAttack(OwnerComp)))
		{
			const double Now = OwnerComp.GetWorld()->GetTimeSeconds();
			if (RequestedChildIndex != Index || Now >= NextBranchRequestTime)
			{
				// 무시된 전환 요청을 일정 간격으로 재시도
				RequestedChildIndex = Index;
				NextBranchRequestTime = Now + BranchRequestRetrySeconds;
				OwnerComp.RequestExecution(Selector, OwnerComp.GetActiveInstanceIdx(), Child, Index, EBTNodeResult::Aborted);
			}
			return;
		}
	}

	RequestedChildIndex = INDEX_NONE;
	if (auto* Controller = Cast<ATBMonsterAIController>(OwnerComp.GetAIOwner()); Controller && MoveNode)
	{
		Controller->RefreshCombatPursuit(OwnerComp, *MoveNode);
	}
}

void UBTService_MonsterSkillCooltime::OnCeaseRelevant(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	RequestedChildIndex = INDEX_NONE;
	Super::OnCeaseRelevant(OwnerComp, NodeMemory);
}
