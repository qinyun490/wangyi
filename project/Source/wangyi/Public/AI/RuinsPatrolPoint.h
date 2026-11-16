// 系统：AI / 职责：巡逻路点——继承 ATargetPoint，同 Route 的点连成一条路线，按 Order 排序；排序后的第一个点定义该路线的参数 / 信号：无 / 方法：无（纯数据） / 依赖：ATargetPoint
// 挂载场景：关卡里摆在巡逻路径上，配合 ARuinsPatrolGuard::Populate 使用
#pragma once

#include "Engine/TargetPoint.h"
#include "RuinsPatrolPoint.generated.h"

UCLASS()
class WANGYI_API ARuinsPatrolPoint : public ATargetPoint
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Patrol") FName Route;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Patrol") int32 Order = 0;
    // The first point in sorted order defines the settings for the shared route.
    UPROPERTY(EditAnywhere, Category="Patrol", meta=(ClampMin="0",ClampMax="8")) int32 GuardCount = 1;
    UPROPERTY(EditAnywhere, Category="Patrol") bool bClosedLoop = true;
};
