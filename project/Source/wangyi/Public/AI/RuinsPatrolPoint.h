// 系统：AI / 职责：巡逻路点——继承 ATargetPoint，同 Route 的点连成一条路线，按 Order 排序；排序后的第一个点定义该路线的参数 / 信号：无 / 方法：无（纯数据） / 依赖：ATargetPoint
// 挂载场景：关卡里摆在巡逻路径上，配合 ARuinsPatrolGuard::Populate 使用
#pragma once

#include "Engine/TargetPoint.h"
#include "RuinsPatrolPoint.generated.h"

UCLASS(meta=(DisplayName="遗迹巡逻点"))
class WANGYI_API ARuinsPatrolPoint : public ATargetPoint
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="巡逻", meta=(DisplayName="巡逻路线")) FName Route;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="巡逻", meta=(DisplayName="路点顺序")) int32 Order = 0;
    // 同一路线按顺序排列，首个路点决定整条路线的配置。
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="巡逻怪物数量", ClampMin="0",ClampMax="8")) int32 GuardCount = 1;
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="循环路线")) bool bClosedLoop = true;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="启用伏击")) bool bAmbush = false;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="精英怪物")) bool bElite = false;
};