// 系统：AI / 职责：怪物移速的统一入口与上限夹紧（2026-12-07 治"怪物移动速度太快"） / 信号：无 / 方法：ApplyWalkSpeed, ClampWalkSpeed / 依赖：AMJEnemyBase, UCharacterMovementComponent
// 挂载场景：由 AMJEnemyBase 的所有移速写入点调用（数据资产套用 / 侦察突进 / 各子类构造函数 / 波次与潮汐倍率）；
//           从 MJEnemyBase.cpp 拆出（原文件已 380 行，再加就该超 400 了）

#include "Characters/MJEnemyBase.h"

#include "GameFramework/CharacterMovementComponent.h"

void AMJEnemyBase::ApplyWalkSpeed(float Desired, float CapOverride)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	// CapOverride <= 0 → 用本类默认上限；> 0 → 用调用方给的"本次上限"。
	// 为什么需要它：侦察型的"射完突进"要冲到 1.5 倍，而常规上限（默认 500）会把它夹回原地，
	// 等于把这条设计抹平；突进单独给一个更高的天花板（仍低于玩家冲刺速度）才看得见。
	const float Cap = (CapOverride > 0.f) ? CapOverride : MaxWalkSpeedCap;
	const float Clamped = ClampWalkSpeed(Desired, Cap);
	Movement->MaxWalkSpeed = Clamped;

	if (FMath::IsNearlyEqual(Clamped, Desired))
	{
		return;   // 没被夹住，不用报
	}

	// 被夹住 → 打一条 Warn。**"同型 + 同目标值"只报一次**：
	// 侦察型的基础速 600 本来就在默认上限 500 之上，不去重的话每次刷怪都会刷两行，
	// 真正该被看见的"某个 *= 把谁推到 900"反而被淹掉了。
	// 去重表只有几十个条目、且只在"被夹住"这一条慢路径上访问，不进热路径。
	struct FWarnedSpeed
	{
		FName ClassName;
		float Desired;
	};
	static TArray<FWarnedSpeed> WarnedSpeeds;                 // 只在游戏线程被写（CDO 构造也归游戏线程）
	static constexpr int32 MaxWarnedSpeeds = 64;               // 兜底：异常情况下也不让它无界增长

	const FName ClassName = GetClass()->GetFName();
	bool bAlreadyWarned = false;
	for (const FWarnedSpeed& Warned : WarnedSpeeds)
	{
		if (Warned.ClassName == ClassName && FMath::IsNearlyEqual(Warned.Desired, Desired, 1.f))
		{
			bAlreadyWarned = true;
			break;
		}
	}
	if (bAlreadyWarned)
	{
		return;
	}

	if (WarnedSpeeds.Num() < MaxWarnedSpeeds)
	{
		WarnedSpeeds.Emplace(FWarnedSpeed{ ClassName, Desired });
	}
	UE_LOG(LogTemp, Warning, TEXT("[Move] %s 移速被上限夹住 %.0f → %.0f"),
		*GetClass()->GetName(), Desired, Clamped);
}

float AMJEnemyBase::ClampWalkSpeed(float Desired, float Cap)
{
	// 上限 <= 0 视作"没配上限"会跟"想停住"混淆，所以统一按 [0, max(0, Cap)] 夹：
	// 0 秒速是合法意图（定身），负速度不是。
	return FMath::Clamp(Desired, 0.f, FMath::Max(0.f, Cap));
}
