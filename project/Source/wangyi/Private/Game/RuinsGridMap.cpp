#include "Game/RuinsGridMap.h"

namespace RuinsGridMap
{
namespace
{
struct FCellDefinition
{
    const TCHAR* Name;
    int32 Floor;
    int32 X;
    int32 Y;
};

const FCellDefinition Definitions[] = {
#include "../AI/RuinsCells.inl"
};
}

const TArray<FCell>& Cells()
{
    static const TArray<FCell> Table = []
    {
        TArray<FCell> Out;
        Out.Reserve(UE_ARRAY_COUNT(Definitions));
        for (const FCellDefinition& Definition : Definitions)
            Out.Add({FName(Definition.Name), Definition.Floor, Definition.X, Definition.Y});
        return Out;
    }();
    return Table;
}

const FCell* Find(FName Name)
{
    if (Name.IsNone()) return nullptr;
    return Cells().FindByPredicate([Name](const FCell& Cell) { return Cell.Name == Name; });
}

int32 CellIndex(double WorldCoordinate)
{
    return FMath::FloorToInt(WorldCoordinate / 6000.0);
}

TArray<FName> AreaCells(FName Center, int32 Radius)
{
    TArray<FName> Out;
    const FCell* CenterCell = Find(Center);
    if (!CenterCell) return Out;
    Radius = FMath::Clamp(Radius, 0, 8);
    for (const FCell& Cell : Cells())
    {
        if (Cell.Floor != CenterCell->Floor) continue;
        if (FMath::Abs(Cell.X - CenterCell->X) > Radius) continue;
        if (FMath::Abs(Cell.Y - CenterCell->Y) > Radius) continue;
        Out.Add(Cell.Name);
    }
    return Out;
}
}
