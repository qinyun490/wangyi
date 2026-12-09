// 系统：诊断 / 职责：跨系统轻量性能计数——只累加、不打日志，帧时间汇总由 ARuinsSquadDirector 统一输出 / 信号：无 / 方法：RuinsPerfBindGCCounter, FRuinsScopeTimer / 依赖：Core, CoreUObject（GC 回调）
// 挂载场景：ARuinsSquadDirector::Tick（汇总输出）＋ ARuinsMapHUD::DrawHUD（HUD 耗时）＋ AEnemyCharacter::Tick（怪 tick 耗时）＋ 各 MoveTo* 调用点（路径请求）
#pragma once

#include "CoreMinimal.h"

/**
 * 一帧内各子系统的计数与耗时（2026-12-08 加，为了"量出卡顿真因"而不是猜）。
 *
 * 口径：
 *   · 这里**只累加**，一次日志都不打。所有输出都在 ARuinsSquadDirector 的 5 秒汇总里，
 *     这样"仪表本身"不会变成新的刷屏源，也不会在热路径上做字符串拼接。
 *   · 计数是**进程级累计值**，汇总方自己取差（差分会得到"本窗口"的增量）。
 *   · 之所以放全局而不是挂在某个 Actor 上：路径请求发生在行为树任务里（不知道调度器是谁），
 *     怪 tick 发生在每只怪身上，HUD 发生在 HUD 上——只有全局计数器能把它们汇到同一行。
 *
 * 已知边界：这不是 Unreal Insights 的替代品。它只能回答"哪个子系统自己花了多少"，
 * 回答不了"引擎内部（导航系统异步寻路、物理、渲染）花了多少"——那是 frame delta 与 hitch 的差额。
 */
struct FRuinsPerfCounters
{
	/** MoveTo* 里**真正会去查导航**的请求次数（bUsePathfinding=true 的那一次）。
	 *  直线兜底（bUsePathfinding=false）不查导航，不计入这里，免得这个数字失去意义。 */
	int32 PathRequests = 0;

	/** 其中"寻路失败 → 退化直线"的次数：这张图导航网格不连通，这个比例直接说明有多少次寻路是白花的 */
	int32 PathFindFailures = 0;

	/** World->SpawnActor 实际成功次数（编队生成；强力型单独刷也算） */
	int32 ActorsSpawned = 0;
	/** Destroy() 实际调用次数（只统计编队调度器的"离场销毁"，死亡走死亡动画不计入） */
	int32 ActorsDestroyed = 0;

	/** 生成/销毁**自身**累计耗时（秒）：SpawnActor / Destroy 前后取差，用来验证"生成开销大不大" */
	double SpawnSeconds = 0.0;
	double DestroySeconds = 0.0;

	/** 调度器 Tick 自身累计耗时（秒）：含补刷、离场、看门狗以外的那部分逻辑 */
	double SquadTickSeconds = 0.0;

	/** 世界 Tick（UWorld::Tick）累计耗时（秒）。
	 *  这是**关键分界**：帧时长 - 世界 Tick = 帧循环里世界之外的开销
	 *  （渲染线程同步、Slate、GC、任务图、帧率限制……）。
	 *  没有它就只能猜"是不是引擎里别的东西"，有了它至少能把锅分给"世界里 / 世界外"。 */
	double WorldTickSeconds = 0.0;
	/** 正在计时的那次世界 Tick 的起点（OnWorldTickStart 写、OnWorldTickEnd 取差） */
	double WorldTickStartSeconds = 0.0;

	/** 所有 AEnemyCharacter::Tick 的合计耗时（秒）：用来回答"42 只怪的 tick 是不是主因" */
	double ControllerTickSeconds = 0.0;   // AI 控制器 tick 合计（行为树+路径跟随）
	double EnemyTickSeconds = 0.0;

	/** HUD DrawHUD 合计耗时（秒）、最近一次的耗时（秒）与调用次数。
	 *  只留"最近一次"而不是"峰值"：峰值由汇总方在窗口内取 max，
	 *  否则跨窗口的峰值会一直不降，看不出"这一窗口到底有没有尖峰"。 */
	double HudDrawSeconds = 0.0;
	double HudDrawLastSeconds = 0.0;
	int32 HudDrawCalls = 0;

	/** GC 次数（PostGarbageCollect 计数） */
	int32 GarbageCollects = 0;
};

/** 进程级唯一实例（定义在 RuinsPerfStats.cpp） */
extern FRuinsPerfCounters GRuinsPerf;

/**
 * 绑定 GC 计数回调。进程内只绑一次（重复调用是空操作）。
 * 由 ARuinsSquadDirector::Tick 首次运行时调用——不放在构造函数里，
 * 因为构造/销毁多次会重复绑定，导致一次 GC 被数成多次。
 */
void RuinsPerfBindGCCounter();

/**
 * 绑定"世界 Tick 耗时"回调（FWorldDelegates::OnWorldTickStart/OnWorldTickEnd）。
 * 进程内只绑一次。由 ARuinsSquadDirector::Tick 首次运行时调用。
 */
void RuinsPerfBindWorldTick();

/**
 * 作用域计时器：构造取时、析构把耗时累加到 Target。
 * 用 RAII 而不是手工前后取差，是因为被计时的函数里有多处 early return，
 * 手工写法漏一个分支就会把耗时吞掉。零分配、零日志。
 */
struct FRuinsScopeTimer
{
	explicit FRuinsScopeTimer(double& InTarget)
		: Target(InTarget), Start(FPlatformTime::Seconds()) {}
	~FRuinsScopeTimer() { Target += FPlatformTime::Seconds() - Start; }

	FRuinsScopeTimer(const FRuinsScopeTimer&) = delete;
	FRuinsScopeTimer& operator=(const FRuinsScopeTimer&) = delete;

private:
	double& Target;
	double Start;
};
