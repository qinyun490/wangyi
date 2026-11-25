// 系统：UI / 职责：仓库视图（Slate）——把仓库与背包拼成一个可拖拽的格子界面 / 信号：无 / 方法：Make / 依赖：URuinsQuests, UInventoryComponent, SWidget
// 挂载场景：由 UStorageScreen 通过 NativeWidgetHost 承载
#pragma once
#include "CoreMinimal.h"
class UInventoryComponent;
class URuinsQuests;
class SWidget;
struct FStorageView
{
    TSharedRef<SWidget> Make(URuinsQuests* Profile,UInventoryComponent* Pack,FSimpleDelegate Close);
    TWeakPtr<SWidget> FocusTarget;
};
