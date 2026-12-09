// 系统：诊断 / 职责：编队调度器上的"帧时间与顿卡现场"仪表——帧时长环形缓冲（均值/p95/峰/掉帧计数）、
//       单帧顿卡现场（含最近事件）、5 秒汇总（含各子系统耗时分解） / 信号：无 / 方法：TickFrameInstrument, PushSquadEvent, DescribeRecentEvents, LogFrameWindow / 依赖：ARuinsSquadDirector, Systems/RuinsPerfStats, AEnemyCharacter
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（从 RuinsSquadDirector.cpp 拆出，2026-12-08，守 ≤400 行）
//
// 设计口径（为什么这么做）：
//   ① 帧时长用 **FPlatformTime::Seconds() 前后取差**，不信 DeltaSeconds — 后者会被引擎的
//      帧率平滑/固定步长修饰（-nullrhi 下尤其明显），拿它算 p95 会把尖峰抹平。
//   ② 环形缓冲定长（600 格），每帧只写一个 float + 几个整数，**不做字符串拼接**；
//      格式化只发生在 5 秒输出时。
//   ③ 顿卡现场同一秒最多一条（否则一次 GC 能刷出几十行，日志反而没法看）。
//   ④ "最近 1 秒的生成/销毁/路径请求"用 8 个 0.125 秒的桶算，不为每帧存历史。

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"   // TActorIterator（只在 5 秒汇总/顿卡现场里走，热路径不碰）

void ARuinsSquadDirector::PushSquadEvent(const FString& Event)
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	EventRing[EventRingNext] = FString::Printf(TEXT("%.1fs %s"), Now, *Event);
	EventRingNext = (EventRingNext + 1) % EventRingCapacity;
	EventRingCount = FMath::Min(EventRingCount + 1, EventRingCapacity);
}

FString ARuinsSquadDirector::DescribeRecentEvents() const
{
	if (EventRingCount == 0)
	{
		return TEXT("<无>");
	}

	// 从最旧到最新拼（环形缓冲里 EventRingNext 是"下一个要写的格子"）
	FString Out;
	for (int32 i = 0; i < EventRingCount; ++i)
	{
		const int32 Index = (EventRingNext - EventRingCount + i + EventRingCapacity * 2) % EventRingCapacity;
		if (Out.Len() > 0)
		{
			Out += TEXT("；");
		}
		Out += EventRing[Index];
	}
	return Out;
}

void ARuinsSquadDirector::TickFrameInstrument(float DeltaSeconds)
{
	if (!bEnableFrameInstrument)
	{
		return;
	}

	// 幂等：GC / 世界 Tick 回调只绑一次（重复绑会把一次 GC 数成多次）
	RuinsPerfBindGCCounter();
	RuinsPerfBindWorldTick();

	// ---- ① 采样帧时长（真实时间取差）----
	const double NowSeconds = FPlatformTime::Seconds();
	float FrameMs = 0.f;
	if (LastFrameSampleSeconds > 0.0)
	{
		const double Delta = NowSeconds - LastFrameSampleSeconds;
		// 读图/加载/断点会让"帧"长达几秒 —— 那是加载不是顿卡，记进去只会污染 p95
		if (Delta > 0.0 && Delta < 2.0)
		{
			FrameMs = static_cast<float>(Delta * 1000.0);
		}
	}
	LastFrameSampleSeconds = NowSeconds;

	if (FrameMs <= 0.f)
	{
		return;
	}

	// 窗口/分桶一律用**真实**帧时长推进。
	// 不能用 DeltaSeconds：实测这张图满负载时引擎把 DeltaSeconds 夹到了 ~83ms，
	// 而真实帧是 ~330ms —— 用它会算出"5 秒窗口里只有 1.4 秒"，窗口统计全错。
	const float FrameSeconds = FrameMs * 0.001f;

	// ---- ② 全局计数的本帧增量（走分桶，供"最近 1 秒"用）----
	const int32 FrameSpawn = GRuinsPerf.ActorsSpawned - LastSpawnTotal;
	const int32 FrameDestroy = GRuinsPerf.ActorsDestroyed - LastDestroyTotal;
	const int32 FramePath = GRuinsPerf.PathRequests - LastPathTotal;
	LastSpawnTotal = GRuinsPerf.ActorsSpawned;
	LastDestroyTotal = GRuinsPerf.ActorsDestroyed;
	LastPathTotal = GRuinsPerf.PathRequests;

	FastSpawn[FastBucketIndex] += FrameSpawn;
	FastDestroy[FastBucketIndex] += FrameDestroy;
	FastPath[FastBucketIndex] += FramePath;

	FastBucketElapsed += FrameSeconds;
	while (FastBucketElapsed >= 0.125f)
	{
		FastBucketElapsed -= 0.125f;
		FastBucketIndex = (FastBucketIndex + 1) % FastWindowBuckets;
		FastSpawn[FastBucketIndex] = 0;
		FastDestroy[FastBucketIndex] = 0;
		FastPath[FastBucketIndex] = 0;
	}

	// ---- ③ 窗口统计 ----
	FrameRing[FrameRingNext] = FrameMs;
	FrameRingNext = (FrameRingNext + 1) % FrameRingCapacity;
	FrameRingCount = FMath::Min(FrameRingCount + 1, FrameRingCapacity);
	FrameWindowFrames += 1;
	FrameWindowSeconds += FrameSeconds;

	// 子系统峰值（窗口内取 max）：怪 tick / HUD / 调度器自身 / 世界 Tick，都按"本帧增量"取
	WindowEnemyTickMax = FMath::Max(WindowEnemyTickMax, static_cast<float>(GRuinsPerf.EnemyTickSeconds - LastEnemyTickTotal));
	LastEnemyTickTotal = GRuinsPerf.EnemyTickSeconds;
	WindowHudMax = FMath::Max(WindowHudMax, static_cast<float>(GRuinsPerf.HudDrawLastSeconds));
	WindowSquadTickMax = FMath::Max(WindowSquadTickMax, static_cast<float>(GRuinsPerf.SquadTickSeconds - LastSquadTickTotal));
	LastSquadTickTotal = GRuinsPerf.SquadTickSeconds;
	WindowWorldTickMax = FMath::Max(WindowWorldTickMax, static_cast<float>(GRuinsPerf.WorldTickSeconds - LastWorldTickTotal));
	LastWorldTickTotal = GRuinsPerf.WorldTickSeconds;

	// ---- ④ 顿卡现场（同一秒最多一条）----
	if (FrameMs > HitchThresholdMs && (NowSeconds - LastHitchLogSeconds) >= 1.0)
	{
		LastHitchLogSeconds = NowSeconds;

		int32 RecentSpawn = 0;
		int32 RecentDestroy = 0;
		int32 RecentPath = 0;
		for (int32 i = 0; i < FastWindowBuckets; ++i)
		{
			RecentSpawn += FastSpawn[i];
			RecentDestroy += FastDestroy[i];
			RecentPath += FastPath[i];
		}

		// 一次遍历同时拿"怪多少只"和"Actor 总数"（只在顿卡/汇总时走，不在每帧路径上）
		int32 EnemyActors = 0;
		int32 TotalActors = 0;
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				++TotalActors;
				if (It->IsA<AEnemyCharacter>())
				{
					++EnemyActors;
				}
			}
		}

		int32 CombatSquads = 0;
		for (const FSquad& Squad : Squads)
		{
			if (Squad.bInCombat)
			{
				++CombatSquads;
			}
		}

		UE_LOG(LogTemp, Warning, TEXT("[Hitch] 帧 %.1f ms：怪 %d / 队伍 %d / 刚生成 %d 刚销毁 %d / 路径请求(最近1s) %d / 在战 %d 队 / Actor 总数 %d / 最近事件=%s"),
			FrameMs, EnemyActors, Squads.Num(), RecentSpawn, RecentDestroy, RecentPath, CombatSquads, TotalActors,
			*DescribeRecentEvents());
	}

	// ---- ⑤ 5 秒汇总 ----
	if (FrameWindowSeconds >= FrameLogInterval)
	{
		LogFrameWindow(static_cast<float>(NowSeconds));
	}
}

void ARuinsSquadDirector::LogFrameWindow(float NowSeconds)
{
	// 取"本窗口"的样本：最近 FrameWindowFrames 个（环形缓冲里倒着数）
	const int32 SampleCount = FMath::Clamp(FrameWindowFrames, 0, FrameRingCount);
	TArray<float> Sorted;
	Sorted.Reserve(SampleCount);
	double SumMs = 0.0;
	float MaxMs = 0.f;
	int32 HitchCount = 0;
	for (int32 i = 0; i < SampleCount; ++i)
	{
		const int32 Index = (FrameRingNext - 1 - i + FrameRingCapacity * 2) % FrameRingCapacity;
		const float Sample = FrameRing[Index];
		Sorted.Add(Sample);
		SumMs += Sample;
		MaxMs = FMath::Max(MaxMs, Sample);
		if (Sample > HitchThresholdMs)
		{
			++HitchCount;
		}
	}
	Sorted.Sort();

	const double MeanMs = (SampleCount > 0) ? (SumMs / SampleCount) : 0.0;
	const float P95Ms = (SampleCount > 0)
		? Sorted[FMath::Clamp(FMath::CeilToInt(SampleCount * 0.95f) - 1, 0, SampleCount - 1)]
		: 0.f;

	// 怪/队伍现况（5 秒一次的全量遍历，代价可以忽略）
	int32 EnemyActors = 0;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
		{
			++EnemyActors;
		}
	}

	// 本窗口的生成/销毁/路径请求 = 全局累计差
	const int32 Spawned = GRuinsPerf.ActorsSpawned - WindowPrev.ActorsSpawned;
	const int32 Destroyed = GRuinsPerf.ActorsDestroyed - WindowPrev.ActorsDestroyed;
	const int32 PathRequests = GRuinsPerf.PathRequests - WindowPrev.PathRequests;
	const int32 GCFreed = GRuinsPerf.GarbageCollects - WindowPrev.GarbageCollects;
	const double SpawnMs = (GRuinsPerf.SpawnSeconds - WindowPrev.SpawnSeconds) * 1000.0;
	const double DestroyMs = (GRuinsPerf.DestroySeconds - WindowPrev.DestroySeconds) * 1000.0;
	const double EnemyTickMs = (GRuinsPerf.EnemyTickSeconds - WindowPrev.EnemyTickSeconds) * 1000.0;
	const double ControllerTickMs = (GRuinsPerf.ControllerTickSeconds - WindowPrev.ControllerTickSeconds) * 1000.0;
	const double HudMs = (GRuinsPerf.HudDrawSeconds - WindowPrev.HudDrawSeconds) * 1000.0;
	const int32 HudCalls = GRuinsPerf.HudDrawCalls - WindowPrev.HudDrawCalls;
	const double SquadTickMs = (GRuinsPerf.SquadTickSeconds - WindowPrev.SquadTickSeconds) * 1000.0;
	const double WorldTickMs = (GRuinsPerf.WorldTickSeconds - WindowPrev.WorldTickSeconds) * 1000.0;
	const double Frames = FMath::Max(1, FrameWindowFrames);

	// ① 帧时长（需求方要求的主行）
	UE_LOG(LogTemp, Display, TEXT("[Perf] 帧：近%.0f秒 均值 %.1f / p95 %.1f / 峰 %.1f ms（>%.0fms 掉帧 %d 次）｜怪 %d 只 / 队伍 %d 支 / 生成 %d 销毁 %d / 路径请求 %d｜GC %d 次"),
		FrameWindowSeconds, MeanMs, P95Ms, MaxMs, HitchThresholdMs, HitchCount,
		EnemyActors, Squads.Num(), Spawned, Destroyed, PathRequests, GCFreed);

	// ② HUD 绘制（每帧调用，只累加；输出在调度器这边统一做）
	UE_LOG(LogTemp, Display, TEXT("[Perf] HUD 绘制：近%.0f秒 均值 %.2f / 峰 %.2f ms（%d 次调用）"),
		FrameWindowSeconds, (HudCalls > 0 ? HudMs / HudCalls : 0.0), WindowHudMax * 1000.0, HudCalls);

	// ③ 分解：谁花的时间（这是"卡顿真因"要靠的那一行）
	UE_LOG(LogTemp, Display, TEXT("[Perf] 分解：世界tick 均 %.1f / 峰 %.1f（占帧 %.0f%%）｜怪tick 共 %.1f ms（均 %.2f/帧，峰 %.2f）｜控制器tick 共 %.1f ms｜生成 %d 只 共 %.1f ms｜销毁 %d 只 共 %.1f ms｜调度器 共 %.2f ms（峰 %.2f）｜HUD 均 %.2f/帧｜本窗口 %d 帧"),
		WorldTickMs / Frames, WindowWorldTickMax * 1000.0, (MeanMs > 0.0 ? 100.0 * (WorldTickMs / Frames) / MeanMs : 0.0),
		EnemyTickMs, EnemyTickMs / Frames, WindowEnemyTickMax * 1000.0, ControllerTickMs,
		Spawned, SpawnMs, Destroyed, DestroyMs,
		SquadTickMs, WindowSquadTickMax * 1000.0,
		HudCalls > 0 ? HudMs / Frames : 0.0, FrameWindowFrames);

	// ---- 重置窗口 ----
	WindowPrev = GRuinsPerf;
	FrameWindowSeconds = 0.f;
	FrameWindowFrames = 0;
	WindowEnemyTickMax = 0.f;
	WindowHudMax = 0.f;
	WindowSquadTickMax = 0.f;
	WindowWorldTickMax = 0.f;
	(void)NowSeconds;
}
