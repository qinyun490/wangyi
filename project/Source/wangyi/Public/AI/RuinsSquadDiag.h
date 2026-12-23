// 系统：AI / 职责：编队诊断开关（Ruins.SquadDiag）——只有打开时才在看门狗热路径上做同步寻路等重诊断 / 信号：无 / 方法：无 / 依赖：无
// 挂载场景：ARuinsSquadDirector（注册 FAutoConsoleVariableRef）＋ UBTTaskNode_Patrol（跟随诊断）＋ ARuinsSquadDirector::TickHeadWatchdog
#pragma once

#include "CoreMinimal.h"

/**
 * Ruins.SquadDiag（int，默认 0 = 关）。
 *
 * 为什么要有：真机上"卡顿"的成因之一，是队头看门狗在**每帧**做重诊断——
 * 同步全路径查询（UNavigationSystemV1::FindPathToLocationSynchronously）、点投影、
 * 一堆导航数据查询，再打一条字段极长的日志。这些字段只有人工排查时才需要，
 * 不该常驻热路径（尤其这张图的导航网格不连通，多数队伍长期处于"卡住"状态，
 * 于是每队每几秒就来一次同步寻路）。所以：
 *   0  = 关：看门狗只打一行短日志（路线名 / 位移 / 秒数 / 目标距离 / MoveStatus），
 *            热路径上不做任何同步寻路或导航查询；
 *   >0 = 开：恢复完整诊断字段（同步寻路结果、点投影、NavData 名称），供人工排查。
 *
 * 变量实体与 FAutoConsoleVariableRef 都在 RuinsSquadDirector.cpp 里。
 */
extern int32 GRuinsSquadDiag;

// ==== 卡顿分诊开关（2026-12-08，排查"世界 tick 占 93%、我方 tick 仅 0.02ms/帧"）====
// 用法：启动时 -ExecCmds="Ruins.NoWidget 1" / "Ruins.NoBT 1" / "Ruins.NoPerception 1"
// 一次只开一个，对比 [Perf] 帧 的均值，就能定位是哪一子系统在吃 350ms。
extern int32 GRuinsNoWidget;       // 1 = 怪不创建血条 Widget（排除 UWidgetComponent + Slate）
extern int32 GRuinsNoBT;           // 1 = 怪不跑行为树（排除 BT/AI 逻辑）
extern int32 GRuinsNoPerception;   // 1 = 关掉感知组件 tick（排除感知）
extern int32 GRuinsNoMove;         // 1 = 怪禁用移动（排除 CharacterMovement 在重碰撞体上的扫掠开销）
extern int32 GRuinsNoRVO;          // 1 = 怪关掉 RVO 避让（排除避让开销）

extern int32 GRuinsNoPartCollision;  // 1 = 怪的部位碰撞体全部关碰撞（分诊：区分关卡碰撞 vs 怪物部位碰撞）

extern int32 GRuinsSimpleCollision;  // 1=把关卡网格改成「用简单碰撞当复杂碰撞」（默认开；实测能把移动扫掠开销打下去）

extern int32 GRuinsNoAnim;      // 1 = 怪不播动画（分诊：区分动画 vs 移动扫掠）
extern int32 GRuinsNoCapsule;   // 1 = 关掉怪自身胶囊碰撞，保留对世界扫掠（分诊：区分重叠解算 vs 世界扫掠）
extern int32 GRuinsFlatFloor;   // 1 = 平地模式（bAlwaysCheckFloor=false + 平底地板检查，降扫掠开销）

extern float GRuinsMoveInterval;   // >0 时怪物的移动组件按该间隔 tick（秒）——扫掠次数按比例下降，治高面数碰撞上的移动卡顿

extern int32 GRuinsNoPathFollow;  // 1 = 停掉路径跟随组件（分诊：区分「移动扫掠」与「路径跟随/导航查询」）

extern int32 GRuinsNavWalking;   // 1 = 怪物用 MOVE_NavWalking（贴导航走，不做胶囊扫掠）

extern int32 GRuinsNoSweepHits;  // 1 = 胶囊不响应任何碰撞通道（分诊：让移动扫掠打不到东西，验证扫掠是否真因）

extern int32 GRuinsNoNavAffect;   // 1 = 怪的所有组件不参与导航（不弄脏 nav octree、不触发导航重建）

extern float GRuinsAILODDistance;  // >0 时：离玩家超过该距离（厘米）的怪不移动（AI 移动 LOD，治移动开销）

// ==== 编队队头侧向绕行（2026-12-10 治"楼梯前卡住"）====
// 1 = 开（默认）：队头 MoveStatus=Moving 但速度≈0 持续 1.5 秒时，左右各试一次 200cm 的 MoveTo，
//     成功就绕 2 秒再回路径点；0 = 关（对照用，可复现"顶住不动"）。
// 变量实体与 FAutoConsoleVariableRef 在 RuinsSquadDirector_Watchdog.cpp。
extern int32 GRuinsSquadSideStep;

// 怪物网格相对 Actor 的 Yaw 偏移（2026-12-23：美术前向 +Y，默认 -90 对齐 Actor +X）
extern float GRuinsEnemyMeshYaw;
