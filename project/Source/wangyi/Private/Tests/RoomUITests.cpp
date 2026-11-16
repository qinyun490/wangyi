#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "UI/RoomMenuWidget.h"
#include "UI/RoomSlotWidget.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Components/VerticalBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"

namespace RoomUITest
{
// Build transient designer fixtures only in tests. Production never builds widget layouts.
UClass* MakeBlueprint(UClass* Parent, int32 Page)
{
    UWidgetBlueprint* BP = CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
        Parent, GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UWidgetBlueprint::StaticClass()),
        BPTYPE_Normal, UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
    if (!BP->WidgetTree) BP->WidgetTree = NewObject<UWidgetTree>(BP, TEXT("WidgetTree"));
    UVerticalBox* Root = BP->WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DesignerRoot"));
    BP->WidgetTree->RootWidget = Root;
    auto Add = [&](UClass* Class, const TCHAR* Name)
    {
        Root->AddChild(BP->WidgetTree->ConstructWidget<UWidget>(Class, Name));
    };
    if (Page == 0) Add(UButton::StaticClass(), TEXT("ViewRoomsButton"));
    if (Page == 1)
    {
        Add(UVerticalBox::StaticClass(), TEXT("RoomList"));
        Add(UButton::StaticClass(), TEXT("DemoRoomsButton"));
        Add(UButton::StaticClass(), TEXT("CreateRoomButton"));
    }
    if (Page == 2)
    {
        Add(UEditableTextBox::StaticClass(), TEXT("NameInput"));
        Add(UComboBoxString::StaticClass(), TEXT("ModeInput"));
        Add(UComboBoxString::StaticClass(), TEXT("CapacityInput"));
        Add(UTextBlock::StaticClass(), TEXT("ErrorText"));
        Add(UButton::StaticClass(), TEXT("ConfirmCreateButton"));
    }
    if (Page == 3)
    {
        Add(UButton::StaticClass(), TEXT("ReadyButton"));
        Add(UButton::StaticClass(), TEXT("StartGameButton"));
        Add(UTextBlock::StaticClass(), TEXT("StatusText"));
    }
    if (Page == 5)
    {
        Add(UTextBlock::StaticClass(), TEXT("RoomNameText"));
        Add(UTextBlock::StaticClass(), TEXT("PlayerCountText"));
        Add(UButton::StaticClass(), TEXT("JoinButton"));
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (UWidgetBlueprintGeneratedClass* Generated = Cast<UWidgetBlueprintGeneratedClass>(BP->GeneratedClass))
        Generated->bCanCallInitializedWithoutPlayerContext = true;
    return BP->Status == BS_Error ? nullptr : BP->GeneratedClass;
}
}

// 覆盖范围说明（2026-11-16 收窄）：
// 本测试只验「不依赖服务器的 UI 面」——蓝图能否编译出控件树、BindWidget 绑定是否真的生效、
// 页面导航（首页 → 列表 → 创建 → 大堂 → 首页）、创建表单校验、本地房主状态机。
//
// 删掉的那些断言（LoadDemoRooms / JoinRoom / Ready / 房主解散房间）不是"测不了就算了"，
// 而是它们断言的前提已经取消：房间列表从「UI 本地数组」迁到了「服务器权威的 ALobbyGameState::Rooms」，
// 加入与创建都走 AMatchPlayerController 的 Server RPC
// （见 URoomMenuWidget::LoadDemoRooms/CreateRoom/JoinRoom 里必须先 `Cast<AMatchPlayerController>(GetOwningPlayer())` 的分支）。
// 而本夹具用 UWorld::CreateWorld 造的是裸世界：既没有 ALobbyGameState，也没有 OwningPlayer，
// 且本文件自己设了 bCanCallInitializedWithoutPlayerContext = true（明确声明"无玩家上下文"）——
// 两边互斥，那些断言永远不会通过，留着只会变成"一直红着、又没人敢删"的假测试。
// 要覆盖房间流程，需要另起一条带「本地玩家 + PlayerState + LobbyGameState」夹具的测试。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlueprintRoomUITest, "Wangyi.UI.BlueprintRoomFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlueprintRoomUITest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    UClass* HomeClass = RoomUITest::MakeBlueprint(URoomMenuWidget::StaticClass(), 0);
    UClass* ListClass = RoomUITest::MakeBlueprint(URoomPageWidget::StaticClass(), 1);
    UClass* CreateClass = RoomUITest::MakeBlueprint(URoomPageWidget::StaticClass(), 2);
    UClass* LobbyClass = RoomUITest::MakeBlueprint(URoomPageWidget::StaticClass(), 3);
    UClass* RowClass = RoomUITest::MakeBlueprint(URoomSlotWidget::StaticClass(), 5);
    TestNotNull(TEXT("Home Blueprint compiled"), HomeClass);
    TestNotNull(TEXT("List Blueprint compiled"), ListClass);
    TestNotNull(TEXT("Create Blueprint compiled"), CreateClass);
    TestNotNull(TEXT("Lobby Blueprint compiled"), LobbyClass);
    TestNotNull(TEXT("Row Blueprint compiled"), RowClass);
    URoomMenuWidget* Menu = HomeClass ? CreateWidget<URoomMenuWidget>(World, HomeClass) : nullptr;
    if (TestNotNull(TEXT("Blueprint menu"), Menu))
    {
        Menu->RoomsWidgetClass = ListClass;
        Menu->CreateRoomWidgetClass = CreateClass;
        Menu->LobbyWidgetClass = LobbyClass;
        Menu->RoomSlotWidgetClass = RowClass;
        if (TestNotNull(TEXT("Designer button bound"), Menu->ViewRoomsButton.Get()))
            Menu->ViewRoomsButton->OnClicked.Broadcast();
        TestEqual(TEXT("Bound home button opens list"), Menu->GetPage(), 1);
        // 本夹具没有 ALobbyGameState，房间列表按设计读到空（列表是服务器权威，UI 不在本地增删）
        TestEqual(TEXT("No lobby GameState means empty list"), Menu->GetRoomCount(), 0);

        // 创建房间页：表单校验 + 本地状态机（这两段不依赖服务器，裸世界里可验）
        Menu->ShowCreateRoom();
        TestEqual(TEXT("Create page opened"), Menu->GetPage(), 2);
        Menu->CreateRoom();
        TestEqual(TEXT("Empty name rejected"), Menu->GetPage(), 2);
        URoomPageWidget* Form = Menu->GetActivePageWidget();
        if (TestNotNull(TEXT("Form created"), Form) && TestNotNull(TEXT("Designer input bound"), Form->NameInput.Get()) && Form->ConfirmCreateButton)
        {
            Form->NameInput->SetText(FText::FromString(TEXT("My Blueprint Room")));
            Form->ConfirmCreateButton->OnClicked.Broadcast();
            TestTrue(TEXT("Created host"), Menu->IsHost());
            TestEqual(TEXT("Create switches to lobby"), Menu->GetPage(), 3);
            Menu->StartGame();
            TestEqual(TEXT("Start preview"), Menu->GetPage(), 4);
        }
        Menu->ShowHome();
        TestEqual(TEXT("Home restored"), Menu->GetPage(), 0);
    }
    World->DestroyWorld(false);
    return true;
}
#endif
