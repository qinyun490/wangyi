// 系统：性能 / 职责：关卡碰撞优化入口的声明（用简单碰撞当复杂碰撞，治角色移动扫掠卡顿） / 信号：无 / 方法：FRuinsCollisionFix::ApplyToLevel / 依赖：ULevel
// 挂载场景：ARuinsSquadDirector::RegisterLevel 调用；实现见 Private/Systems/RuinsCollisionFix.cpp（含原理与实测数据）

#pragma once

#include "CoreMinimal.h"

class ULevel;

struct FRuinsCollisionFix
{
	/** 对子关卡里"带简单碰撞体"的静态网格改走简单碰撞；返回改动数量。受 Ruins.SimpleCollision 开关控制 */
	static int32 ApplyToLevel(ULevel* Level);
};
