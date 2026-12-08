// 系统：诊断 / 职责：跨系统性能计数的实体与 GC 回调绑定 / 信号：PostGarbageCollect → GC 计数 / 方法：RuinsPerfBindGCCounter / 依赖：RuinsPerfStats.h, UObjectGlobals.h

#include "Systems/RuinsPerfStats.h"

#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

FRuinsPerfCounters GRuinsPerf;

void RuinsPerfBindGCCounter()
{
	// 只绑一次：这个函数会被每张地图的调度器各调一次，重复绑定会让一次 GC 被数成 N 次。
	static bool bBound = false;
	if (bBound)
	{
		return;
	}
	bBound = true;

	// 用 PostGarbageCollect（GC 结束、purge 之后）而不是 Pre：顿卡如果来自 GC，
	// 时间点落在"这一帧的 GC 结束"附近，和 hitch 记录对得上。
	FCoreUObjectDelegates::GetPostGarbageCollect().AddLambda([]()
	{
		++GRuinsPerf.GarbageCollects;
	});
}

void RuinsPerfBindWorldTick()
{
	static bool bBound = false;
	if (bBound)
	{
		return;
	}
	bBound = true;

	// OnWorldTickStart/End 把 UWorld::Tick 夹在中间：这段包含 Actor tick、AI、行为树、感知、
	// 物理、导航系统更新——也就是"游戏线程世界里"的全部开销。
	// 帧时长 - 这段 = 世界之外的开销（渲染线程同步 / Slate / GC / 任务图 / 帧率限制）。
	FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* /*World*/, ELevelTick /*TickType*/, float /*DeltaSeconds*/)
	{
		GRuinsPerf.WorldTickStartSeconds = FPlatformTime::Seconds();
	});
	FWorldDelegates::OnWorldTickEnd.AddLambda([](UWorld* /*World*/, ELevelTick /*TickType*/, float /*DeltaSeconds*/)
	{
		const double Start = GRuinsPerf.WorldTickStartSeconds;
		if (Start > 0.0)
		{
			GRuinsPerf.WorldTickSeconds += FPlatformTime::Seconds() - Start;
			GRuinsPerf.WorldTickStartSeconds = 0.0;
		}
	});
}
