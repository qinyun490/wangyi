#pragma once
#include "CoreMinimal.h"

class UInventoryComponent;
class UStorageScreen;
class FSlateWindowElementList;
struct FGeometry;
struct FInventoryItem;

// 仓库、背包与交易预览共用物品图层。交易变化只叠加在左上角，保留右上角的实际堆叠数。
struct FStorageItemPaint
{
    const UStorageScreen* Style = nullptr;
    bool Hovered = false;
    bool Equipped = false;
    bool Ghost = false;
    bool OverTarget = false;
    bool Valid = false;
    bool Selected = false;
    int32 Delta = 0;

    void Draw(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer,
        UInventoryComponent* Bag, const FInventoryItem& Item, FVector2D Position, FVector2D Size, bool Rotated) const;
};
