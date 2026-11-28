#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Quests/RuinsQuests.h"
#include "Gameplay/RaidLoot.h"
#include "DataTableUtils.h"
#include "UObject/UnrealType.h"
#include "Blueprint/WidgetTree.h"
#include "WidgetBlueprint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEditorAuthoringLabelsTest, "Wangyi.Editor.ChineseAuthoringLabels",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEditorAuthoringLabelsTest::RunTest(const FString&)
{
    auto CheckField = [this](const UStruct* Owner, FName Name, const TCHAR* Expected)
    {
        const FProperty* Field = Owner->FindPropertyByName(Name);
        if (TestNotNull(*Name.ToString(), Field))
        {
            TestEqual(*Name.ToString(), Field->GetDisplayNameText().ToString(), FString(Expected));
        }
    };
    CheckField(FRuinsQuest::StaticStruct(), GET_MEMBER_NAME_CHECKED(FRuinsQuest, Requires), TEXT("前置条件组"));
    CheckField(FQuestRequirement::StaticStruct(), GET_MEMBER_NAME_CHECKED(FQuestRequirement, bAny), TEXT("完成组内任一任务即可"));
    CheckField(FCampPrice::StaticStruct(), GET_MEMBER_NAME_CHECKED(FCampPrice, Sell), TEXT("商店回收单价"));
    CheckField(FMonsterMaterialDrop::StaticStruct(), GET_MEMBER_NAME_CHECKED(FMonsterMaterialDrop, Chance), TEXT("掉落概率"));
    TestEqual(TEXT("任务目标下拉选项"), StaticEnum<EQuestGoal>()->GetDisplayNameTextByValue(
        static_cast<int64>(EQuestGoal::Deliver)).ToString(), FString(TEXT("提交物品")));

    const UDataTable* Items = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    if (TestNotNull(TEXT("物品表"), Items))
    {
        const FProperty* Column = Items->FindTableProperty(GET_MEMBER_NAME_CHECKED(FItemDefinition, MaxStackSize));
        if (TestNotNull(TEXT("用原字段名查找堆叠上限"), Column))
        {
            TestEqual(TEXT("表格列标题"), DataTableUtils::GetPropertyDisplayName(Column, FString()).ToString(),
                FString(TEXT("堆叠上限")));
            TestEqual(TEXT("表格导出字段名"), DataTableUtils::GetPropertyExportName(Column), FString(TEXT("MaxStackSize")));
        }
    }
    const UWidgetBlueprint* Board = LoadObject<UWidgetBlueprint>(nullptr,
        TEXT("/Game/界面/任务/WBP_任务详情.WBP_任务详情"));
    if (TestNotNull(TEXT("委托详情控件蓝图"), Board) && TestNotNull(TEXT("设计器控件树"), Board->WidgetTree.Get()))
    {
        const UWidget* Button = Board->WidgetTree->FindWidget(TEXT("AcceptButton"));
        if (TestNotNull(TEXT("接取按钮按原绑定名查找"), Button))
        {
            TestEqual(TEXT("设计器层级标签"), Button->GetLabelText().ToString(), FString(TEXT("接取按钮")));
        }
    }
    return true;
}
#endif
