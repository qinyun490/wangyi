// 系统：游戏 / 职责：巡逻路线定义（样条），第 0 个点=入口边缘、最后一个点=出口边缘；供巡逻队刷怪器挑路、供敌人沿路行进 / 信号：无 / 方法：GetRouteLength, GetEntryLocation, GetExitLocation, GetDistanceAlongRoute, GetLocationAtDistance, IsAtOrPastExit / 依赖：AActor, USplineComponent
// 挂载场景：关卡里从一侧地图边缘拉到另一侧边缘摆一条；不配进刷怪器也会被自动收集
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJPatrolRoute.generated.h"

class USplineComponent;

/**
 * 一条固定巡逻路线。
 *
 * 约定：样条第 0 个点是"入口"（巡逻队从这里刷出来），最后一个点是"出口"（走到就消失）。
 * 两头都摆在地图边缘，中间经过地图内部，队伍就会"从一边进来、从另一边出去"。
 */
UCLASS(meta=(DisplayName="样条巡逻路线"))
class WANGYI_API AMJPatrolRoute : public AActor
{
	GENERATED_BODY()

public:
	AMJPatrolRoute();

	// 路线本体（样条）。在关卡里直接拖点调整走向
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="路线", meta=(DisplayName="路线样条"))
	USplineComponent* Path;

	// 到达出口的判定半径（厘米）：走到离出口这么近就算离场
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="路线", meta = (DisplayName="终点到达半径", ClampMin = "10"))
	float ExitAcceptanceRadius = 300.f;

	// 路线总长度（厘米）
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取路线长度"))
	float GetRouteLength() const;

	// 入口：巡逻队刷出的位置
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取入口位置"))
	FVector GetEntryLocation() const;

	// 出口：走到这里就离场
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取出口位置"))
	FVector GetExitLocation() const;

	// 入口朝向（指向路线的下一段），用于让队伍面朝行进方向刷出
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取入口朝向"))
	FRotator GetEntryRotation() const;

	// 给定世界位置在路线上已经走了多远（厘米）
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取沿线距离"))
	float GetDistanceAlongRoute(UPARAM(DisplayName="世界位置") const FVector& WorldLocation) const;

	// 路线上指定距离处的世界坐标
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="获取指定距离处的位置"))
	FVector GetLocationAtDistance(UPARAM(DisplayName="距离") float Distance) const;

	// 世界位置是否已经走到（或越过）出口
	UFUNCTION(BlueprintPure, Category="路线", meta=(DisplayName="已到达或通过出口"))
	bool IsAtOrPastExit(UPARAM(DisplayName="世界位置") const FVector& WorldLocation) const;
};
