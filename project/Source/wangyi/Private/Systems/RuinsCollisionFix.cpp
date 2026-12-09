// 系统：性能 / 职责：把遗迹关卡里"只有复杂（逐三角面）碰撞"的静态网格改成"用简单碰撞当复杂碰撞"，治角色移动扫掠打爆帧率 / 信号：无 / 方法：ApplyToLevel / 依赖：ULevel, UStaticMeshComponent, UBodySetup
// 挂载场景：由 ARuinsSquadDirector::RegisterLevel 在登记子关卡时调用一次（Ruins.SimpleCollision 开关可关）
//
// 为什么需要（2026-12-08 实测链条）：
//   全开 335 ms/帧 → 禁行为树（怪站住不动）21.7 ms → **禁移动 1.1 ms**；
//   禁感知 / 禁 RVO / 禁 Widget / 禁怪物部位碰撞 都毫无改善（327~474 ms）。
//   结论：44 个角色在关卡的 25~31 万三角面碰撞体上做移动扫掠（FindFloor/Sweep）就是 300ms 的来源。
//   引擎其实一直在警告：LogNavigation: Exporting collision geometry with too many triangles。
//
// 做法：对每个网格，**只在它有简单碰撞体时**才把 CollisionTraceFlag 改成 CTF_UseSimpleAsComplex ——
//   这样查询走凸包，扫掠成本骤降；没有简单碰撞的网格保持原样，避免"怪掉穿地板"。

#include "Systems/RuinsCollisionFix.h"
#include "Engine/Level.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "AI/RuinsSquadDiag.h"

namespace
{
	int32 GSimpleCollisionApplied = 0;
}

int32 FRuinsCollisionFix::ApplyToLevel(ULevel* Level)
{
	if (!Level || GRuinsSimpleCollision <= 0)
	{
		return 0;
	}

	int32 Changed = 0;
	TSet<UStaticMesh*> Visited;
	for (AActor* Actor : Level->Actors)
	{
		if (!Actor)
		{
			continue;
		}
		TArray<UStaticMeshComponent*> Meshes;
		Actor->GetComponents<UStaticMeshComponent>(Meshes);
		for (UStaticMeshComponent* MeshComp : Meshes)
		{
			UStaticMesh* Mesh = MeshComp ? MeshComp->GetStaticMesh() : nullptr;
			if (!Mesh || Visited.Contains(Mesh))
			{
				continue;
			}
			Visited.Add(Mesh);

			UBodySetup* Body = Mesh->GetBodySetup();
			if (!Body)
			{
				continue;
			}
			// 只有"确实带简单碰撞体"的网格才改：没有简单碰撞时改成 SimpleAsComplex 会让它彻底失去碰撞
			if (Body->AggGeom.GetElementCount() <= 0)
			{
				continue;
			}
			if (Body->CollisionTraceFlag == CTF_UseSimpleAsComplex)
			{
				continue;
			}
			Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			MeshComp->RecreatePhysicsState();
			++Changed;
		}
	}

	GSimpleCollisionApplied += Changed;
	if (Changed > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("[Perf] 关卡碰撞优化：%s 的 %d 个网格已改为「用简单碰撞当复杂碰撞」（累计 %d）"),
			*Level->GetName(), Changed, GSimpleCollisionApplied);
	}
	return Changed;
}
