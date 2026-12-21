// 系统：AI / 职责：支援型怪物——巡逻队队尾，背旗带号角；队伍减员或发现玩家后延迟 1 秒吹号穿墙共享玩家位置；L0 2026-12-16 起也能贴身近战 / 信号：OnHornSounded / 方法：构造函数设默认数值, RequestHorn, Tick, Died / 依赖：AMJEnemyBase
// 挂载场景：由巡逻队刷出（固定队尾），资源点驻军可选
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Support.generated.h"

/** 支援型：血量低、视力 2000 听力 1600，价值在那声号角上；按 L0 2026-12-16 也能用近战还手 */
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

	// 延迟吹号 / 冷却计时入口
	virtual void Tick(float DeltaTime) override;

	// 死亡：若号角已吹响，把最后已知位置播给其他怪（需求："支援型死后其他怪转去最后已知位置"）
	virtual void Died() override;

	// 近战（L0 2026-12-16 改口径：远程型用弩、其余四型含支援型都用近战）：
	// 伤害倍率必须为 1（以前为了"不攻击"覆写成 0，会让 PerformMelee 打出去也是 0 伤害）。
	virtual float GetVariantDamageMultiplier() const override { return 1.f; }

protected:
	bool bHornSounded = false;
	float HornTimer = 0.f;
	float HornCooldownTimer = 0.f;
};
