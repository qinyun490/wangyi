// 系统：AI / 职责：敌人AI数据资产，定义瞄准误差、反应时间、点射参数等AI数值 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：无（作为资产实例被引用）
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AIDataAsset.generated.h"

UCLASS(meta=(DisplayName="敌人射击参数"))
class WANGYI_API UAIDataAsset : public UDataAsset
{
	GENERATED_BODY()
	
public:
	/** 最大瞄准偏移角(度),越大 AI 越菜 */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (DisplayName = "瞄准误差(度)", ClampMin = 0))
	float AimErrorDegrees = 3.0f;

	/** 瞄准偏移保持多久(秒)后重新随机,体现"固定一段时间" */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (DisplayName = "偏移刷新间隔(秒)", ClampMin = 0.05))
	float AimOffsetRefreshInterval = 1.0f;

	/** 看到玩家后延迟多久才开枪(秒) */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (DisplayName = "反应时间(秒)", ClampMin = 0))
	float ReactionTime = 0.2f;	
	
	/** 一次点射打几发 */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (DisplayName = "点射发数", ClampMin = 1))
	int32 BurstShots = 3;

	/** 点射之间休息多久(秒) */
	UPROPERTY(EditAnywhere, Category = "AI", meta = (DisplayName = "点射间隔(秒)", ClampMin = 0))
	float BurstInterval = 1.0f;
};
