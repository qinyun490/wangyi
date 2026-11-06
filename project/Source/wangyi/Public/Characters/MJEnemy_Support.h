// 系统：AI / 职责：支援型怪物——巡逻队队尾，背旗带号角，无主动攻击能力；队伍减员或发现玩家后延迟 1 秒吹号，穿墙共享玩家位置 / 信号：OnHornSounded / 方法：构造函数设默认数值, SoundHorn / 依赖：AMJEnemyBase
// 挂载场景：由巡逻队刷出（固定队尾），资源点驻军可选
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Support.generated.h"

/** 支援型：血量低、不能攻击、视力 2000 听力 1600，价值全在那声号角上 */
UCLASS()
class WANGYI_API AMJEnemy_Support : public AMJEnemyBase
{
	GENERATED_BODY()

public:
	AMJEnemy_Support();

	// 从"触发"到"吹响"的延迟（需求：1 秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Support", meta = (ClampMin = "0"))
	float HornDelay = 1.0f;

	// 号角影响半径（厘米）：穿墙，不受视线限制
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Support", meta = (ClampMin = "0"))
	float HornRadius = 3000.f;

	// 吹号后进入冷却，避免反复刷屏
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Support", meta = (ClampMin = "0"))
	float HornCooldown = 12.f;

	// 请求吹号（队伍减员 / 发现玩家时调用）。返回是否真的开始了这次吹号
	UFUNCTION(BlueprintCallable, Category = "Enemy|Support")
	bool RequestHorn();

	// 号角是否已经吹响过（用于"支援型死后其他怪转去最后已知位置"）
	UFUNCTION(BlueprintPure, Category = "Enemy|Support")
	bool HasSoundedHorn() const { return bHornSounded; }

	// 事件：号角吹响（蓝图接音效/表现）
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Support")
	void OnHornSounded();

	// 无主动攻击能力：重写武器开火入口，永远不开火
	virtual void Tick(float DeltaTime) override;

	// 死亡：若号角已吹响，把最后已知位置播给其他怪（需求："支援型死后其他怪转去最后已知位置"）
	virtual void Died() override;

	// 无主动攻击能力：把伤害倍率压成 0。
	// 光在数据里写 AttackDamage=0 不够——行为树的 Fire 任务会直接调武器开火，
	// 只要蓝图给它配了武器它就会打人。压成 0 才是真的打不动。
	virtual float GetVariantDamageMultiplier() const override { return 0.f; }

protected:
	bool bHornSounded = false;
	float HornTimer = 0.f;
	float HornCooldownTimer = 0.f;
};
