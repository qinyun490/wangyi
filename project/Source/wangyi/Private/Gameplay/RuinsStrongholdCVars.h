// 系统：玩法 / 职责：怪物据点 CVar 的跨文件声明（定义在 RuinsStrongholdDirector.cpp，Build/Patrol 两段共用） / 信号：无 / 方法：无 / 依赖：无
// 挂载场景：仅 Private 内部使用；不在 Public 暴露。
#pragma once

extern int32 GRuinsStrongholdEnabled;
extern int32 GRuinsStrongholdCount;
extern int32 GRuinsStrongholdChests;
extern int32 GRuinsStrongholdGoldPiles;
extern int32 GRuinsStrongholdGuards;
extern int32 GRuinsStrongholdGoldAmount;
extern int32 GRuinsStrongholdChestGold;
extern float GRuinsStrongholdClusterRadius;
extern int32 GRuinsStrongholdMinContainers;
extern float GRuinsStrongholdMinSeparation;
extern float GRuinsStrongholdPatrolRadius;
extern float GRuinsStrongholdGuardSpeed;
extern float GRuinsStrongholdLootRadius;
extern float GRuinsStrongholdGuardInterval;
extern int32 GRuinsStrongholdGuardsPerFrame;
extern float GRuinsStrongholdFarGuardInterval;
extern float GRuinsStrongholdFarDistance;
extern float GRuinsStrongholdAuditInterval;
