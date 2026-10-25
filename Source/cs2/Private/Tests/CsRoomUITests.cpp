#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "UI/CsRoomMenuWidget.h"
#include "UI/CsRoomSlotWidget.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Components/VerticalBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"

namespace CsRoomUITest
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCsBlueprintRoomUITest, "Cs2.UI.BlueprintRoomFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCsBlueprintRoomUITest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    UClass* HomeClass = CsRoomUITest::MakeBlueprint(UCsRoomMenuWidget::StaticClass(), 0);
    UClass* ListClass = CsRoomUITest::MakeBlueprint(UCsRoomPageWidget::StaticClass(), 1);
    UClass* CreateClass = CsRoomUITest::MakeBlueprint(UCsRoomPageWidget::StaticClass(), 2);
    UClass* LobbyClass = CsRoomUITest::MakeBlueprint(UCsRoomPageWidget::StaticClass(), 3);
    UClass* RowClass = CsRoomUITest::MakeBlueprint(UCsRoomSlotWidget::StaticClass(), 5);
    TestNotNull(TEXT("Home Blueprint compiled"), HomeClass);
    TestNotNull(TEXT("List Blueprint compiled"), ListClass);
    TestNotNull(TEXT("Create Blueprint compiled"), CreateClass);
    TestNotNull(TEXT("Lobby Blueprint compiled"), LobbyClass);
    TestNotNull(TEXT("Row Blueprint compiled"), RowClass);
    UCsRoomMenuWidget* Menu = HomeClass ? CreateWidget<UCsRoomMenuWidget>(World, HomeClass) : nullptr;
    if (TestNotNull(TEXT("Blueprint menu"), Menu))
    {
        Menu->RoomsWidgetClass = ListClass;
        Menu->CreateRoomWidgetClass = CreateClass;
        Menu->LobbyWidgetClass = LobbyClass;
        Menu->RoomSlotWidgetClass = RowClass;
        if (TestNotNull(TEXT("Designer button bound"), Menu->ViewRoomsButton.Get()))
            Menu->ViewRoomsButton->OnClicked.Broadcast();
        TestEqual(TEXT("Bound home button opens list"), Menu->GetPage(), 1);
        TestEqual(TEXT("Empty local list"), Menu->GetRoomCount(), 0);
        Menu->LoadDemoRooms();
        Menu->JoinRoom(1);
        TestEqual(TEXT("Full room rejected"), Menu->GetPage(), 1);
        Menu->JoinRoom(0);
        TestEqual(TEXT("Joined lobby"), Menu->GetPage(), 3);
        UCsRoomPageWidget* Lobby = Menu->GetActivePageWidget();
        if (TestNotNull(TEXT("Lobby created"), Lobby) && TestNotNull(TEXT("Ready button bound"), Lobby->ReadyButton.Get())) Lobby->ReadyButton->OnClicked.Broadcast();
        TestTrue(TEXT("Ready toggle"), Menu->IsReady());
        Menu->StartGame();
        TestEqual(TEXT("Guest cannot start"), Menu->GetPage(), 3);
        Menu->LeaveRoom();
        Menu->ShowCreateRoom();
        Menu->CreateRoom();
        TestEqual(TEXT("Empty name rejected"), Menu->GetPage(), 2);
        UCsRoomPageWidget* Form = Menu->GetActivePageWidget();
        if (TestNotNull(TEXT("Form created"), Form) && TestNotNull(TEXT("Designer input bound"), Form->NameInput.Get()) && Form->ConfirmCreateButton)
        {
            Form->NameInput->SetText(FText::FromString(TEXT("My Blueprint Room")));
            Form->ConfirmCreateButton->OnClicked.Broadcast();
            TestTrue(TEXT("Created host"), Menu->IsHost());
            Menu->StartGame();
            TestEqual(TEXT("Start preview"), Menu->GetPage(), 4);
            Menu->LeaveRoom();
            TestEqual(TEXT("Dissolved host room"), Menu->GetRoomCount(), 2);
        }
        Menu->ShowHome();
        TestEqual(TEXT("Home restored"), Menu->GetPage(), 0);
    }
    World->DestroyWorld(false);
    return true;
}
#endif
