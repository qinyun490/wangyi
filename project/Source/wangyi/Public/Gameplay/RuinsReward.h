// 系统：搜刮 / 职责：固定奖励容器（密码箱等）的奖励堆清单——物品标识 + 数量，按清单顺序装入容器 / 信号：无 / 方法：无 / 依赖：无
// 挂载场景：AExtractionChest::OpenWithReward 与密码箱奖励清单共用，纯数据结构不参与反射
#pragma once
#include "CoreMinimal.h"

/** 一格奖励堆：Item 必须是物品表里的有效 ItemID，Count 不超过该物品的堆叠上限时占一摞。 */
struct FRuinsRewardStack
{
    FName Item;
    int32 Count = 1;
};
