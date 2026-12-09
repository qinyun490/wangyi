// 系统：地图 / 职责：遗迹楼层网格流送——按玩家所在层加载卸载子关卡网格 / 信号：无 / 方法：ARuinsGridMap / 依赖：AActor, ULevelStreaming
#pragma once

#include "CoreMinimal.h"

/**
 * 遗迹网格配置的统一查询入口。
 *
 * 网格数据仍保存在 RuinsCells.inl，PatrolGuard 的流送、联机出生预加载和单机出生
 * 等待都从这里取同一份坐标，避免再硬编码第二套出生网格列表。
 */
namespace RuinsGridMap
{
    struct FCell
    {
        FName Name;
        int32 Floor = 0;
        int32 X = 0;
        int32 Y = 0;
    };

    /** 全部有效网格。 */
    WANGYI_API const TArray<FCell>& Cells();

    /** 按关卡名查找网格；不存在返回 nullptr。 */
    WANGYI_API const FCell* Find(FName Name);

    /** 世界坐标到网格坐标，单元尺寸 6000 cm，与关卡切分一致。 */
    WANGYI_API int32 CellIndex(double WorldCoordinate);

    /**
     * 以 Center 所在网格为中心，返回同一楼层内 |X|、|Y| 差都不超过 Radius 的
     * 有效网格名。Radius=1 即包含对角线邻居的 3×3 范围，地图边缘自动收敛。
     */
    WANGYI_API TArray<FName> AreaCells(FName Center, int32 Radius);
}
