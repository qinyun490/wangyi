// 系统：背包 / 职责：关卡解密密码纸条物品定义的静态兜底查询（不依赖物品表资产） / 信号：无 / 方法：FindPuzzleNoteDefinition / 依赖：FItemDefinition
// 挂载场景：InventoryComponent::GetDefinition 在物品表中查不到时调用；内容来自 Private/Inventory/InventoryPuzzleNotes.cpp
#pragma once

#include "CoreMinimal.h"

struct FItemDefinition;

/** 返回 PuzzleNote1..4 的稳定定义指针；非纸条物品返回 nullptr。 */
const FItemDefinition* FindPuzzleNoteDefinition(FName ItemID);
