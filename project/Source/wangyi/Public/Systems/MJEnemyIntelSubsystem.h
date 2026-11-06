// 系统：AI / 职责：怪物情报广播——号角共享玩家位置、信号箭吸引怪物到落点、同伴发现玩家时同步仇恨 / 信号：无 / 方法：SharePlayerPosition, LureToLocation, SyncAggro / 依赖：UWorldSubsystem, AEnemyCharacter
// 挂载场景：世界子系统，无需摆放；支援型/侦察型/强力型都通过它下发情报
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MJEnemyIntelSubsystem.generated.h"

class AEnemyCharacter;

/**
 * 怪物情报系统。
 *
 * 三种情报共用一个出口，避免每个子类各自实现一套"通知附近的怪"：
 *   1. SharePlayerPosition —— 号角：把玩家位置共享给半径内的怪，它们直接进入战斗。
 *      需求口径：穿墙（号角声本身就是信息传递），但前提是吹号的支援型已经掌握玩家位置。
 *   2. LureToLocation —— 信号箭：把"某个地点"共享给半径内的怪，它们会朝那个点去。
 *      注意这里只写 LastLocation、不写 CurrentEnemy —— 怪是"去查看"，不是"锁定了玩家"。
 *   3. SyncAggro —— 同伴发现玩家时的仇恨同步（强力型靠这个才动）。
 */
UCLASS()
class WANGYI_API UMJEnemyIntelSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 号角：把玩家位置共享给半径内的怪。返回被影响的怪物数量
	UFUNCTION(BlueprintCallable, Category = "Intel")
	int32 SharePlayerPosition(AActor* Source, AActor* Player, const FVector& PlayerLocation, float Radius);

	// 信号箭：吸引半径内的怪前往指定地点。返回被吸引的怪物数量
	UFUNCTION(BlueprintCallable, Category = "Intel")
	int32 LureToLocation(AActor* Source, const FVector& Location, float Radius);

	// 仇恨同步：同伴发现玩家时，让半径内的怪一起锁定玩家（强力型靠这个）
	UFUNCTION(BlueprintCallable, Category = "Intel")
	int32 SyncAggro(AActor* Source, AActor* Player, float Radius);

	// 收集半径内的怪物（Source 自己会被排除）
	void GatherMonstersInRadius(const FVector& Origin, float Radius, AActor* Source, TArray<AEnemyCharacter*>& Out) const;
};
