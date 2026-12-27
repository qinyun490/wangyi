// 系统：背包 / 职责：关卡解密密码纸条的物品定义（代码静态兜底，不改 Content 物品表） / 信号：无 / 方法：FindPuzzleNoteDefinition / 依赖：FItemDefinition, EItemType
// 挂载场景：InventoryComponent::GetDefinition 查表未命中后调用；4 张纸条各对应一个站位，ID 与 URuinsPuzzleSubsystem::MakeNoteItemID 一致

#include "Inventory/InventoryPuzzleNotes.h"
#include "Inventory/ItemTypes.h"

const FItemDefinition* FindPuzzleNoteDefinition(FName ItemID)
{
    static const TArray<FItemDefinition> PaperNotes = [] {
        TArray<FItemDefinition> Entries;
        for (int32 Slot = 0; Slot < 4; ++Slot)
        {
            FItemDefinition Definition;
            Definition.ItemID = FName(*FString::Printf(TEXT("PuzzleNote%d"), Slot + 1));
            Definition.DisplayName = FText::FromString(TEXT("密码纸条"));
            Definition.DisplayCategory = FText::FromString(TEXT("线索"));
            Definition.UsageDescription = FText::FromString(TEXT("拾取后自动查看：揭示一位密码及其位置"));
            Definition.Type = EItemType::Other;
            Definition.SizeX = 1;
            Definition.SizeY = 1;
            Definition.MaxStackSize = 1;
            Definition.ExtractionValue = 0;
            Definition.AllowRotate = false;
            Definition.AllowSafe = false;
            Definition.AllowDrop = false;
            Definition.AllowRaid = false;
            Definition.Weight = 0.f;
            Entries.Add(Definition);
        }
        return Entries;
    }();
    for (const FItemDefinition& Definition : PaperNotes)
        if (Definition.ItemID == ItemID) return &Definition;
    return nullptr;
}
