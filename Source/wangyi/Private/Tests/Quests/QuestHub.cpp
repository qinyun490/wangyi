#include "Quests/RuinsQuests.h"
#include "Quests/CampResident.h"
#include "AI/NavigationSystemConfig.h"
#include "GameFramework/WorldSettings.h"
#include "Engine/GameViewportClient.h"
#include "UI/RuinsStorageView.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UI/QuestBoardScreen.h"
#include "UI/RuinsMenuFrame.h"
#include "UI/CampCommerceScreen.h"
#include "Game/QuestHubMode.h"
#include "Game/RaidExtractionReceipt.h"
#include "Game/RaidAccountSave.h"
#include "JsonObjectConverter.h"
#include "Game/RuinsMapGameMode.h"
#include "Player/MatchPlayerState.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "TimerManager.h"
#include "HttpServerModule.h"
#include "IHttpRouter.h"
#include "HttpPath.h"
#include "HttpServerResponse.h"
#include "Quests/CampStation.h"

static ACampHouseHUD* LocalCampHUD(UWorld* World)
{
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    return PC && PC->IsLocalController() ? Cast<ACampHouseHUD>(PC->GetHUD()) : nullptr;
}

bool URaidLocalPlayer::IsRoomHost(ENetMode Mode)
{
    return Mode == NM_DedicatedServer ||
        (Mode == NM_ListenServer && FParse::Param(FCommandLine::Get(), TEXT("RaidHost")));
}

bool URaidLocalPlayer::SpawnPlayActor(const FString& URL, FString& OutError, UWorld* InWorld)
{
    if (InWorld && InWorld->GetNetMode() == NM_ListenServer && IsRoomHost(InWorld->GetNetMode()))
        return true;
    return Super::SpawnPlayActor(URL, OutError, InWorld);
}

AQuestHubMode::AQuestHubMode()
{
    DefaultPawnClass = ACampResident::StaticClass();
    HUDClass = ACampHouseHUD::StaticClass();
    PlayerStateClass = AMatchPlayerState::StaticClass();
    bStartPlayersAsSpectators = false;
}
void AQuestHubMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    int32 Requested = 3;
    FParse::Value(FCommandLine::Get(), TEXT("RaidPlayerCount="), Requested);
    RaidPlayerCount = FMath::Clamp(Requested, 1, 3);
    UE_LOG(LogTemp, Display, TEXT("营地匹配人数：%d"), RaidPlayerCount);
    if (HostsNetworkCamp())
    {
        auto* Settings = GetWorldSettings();
        Settings->SetNavigationSystemConfigOverride(NewObject<UNullNavSysConfig>(Settings));
    }
}
bool AQuestHubMode::HasCampPanel() const
{
    const auto* HUD = LocalCampHUD(GetWorld());
    return HUD && HUD->HasCampPanel();
}
void AQuestHubMode::ShowBoard(){if(auto* HUD = LocalCampHUD(GetWorld())) HUD->ShowBoard();}
void AQuestHubMode::OpenStorage(){if(auto* HUD = LocalCampHUD(GetWorld())) HUD->OpenStorage();}
void AQuestHubMode::OpenCommerce(ECampAction Action){if(auto* HUD = LocalCampHUD(GetWorld())) HUD->OpenCommerce(Action);}
void AQuestHubMode::ReturnToHouse(){if(auto* HUD = LocalCampHUD(GetWorld())) HUD->ReturnToHouse();}

void ACampHouseHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    ReturnToHouse();
    Super::EndPlay(Reason);
}
void ACampHouseHUD::ShowBoard()
{
 auto* View=GetWorld()->GetGameViewport();
 auto* Q=GetWorld()->GetGameInstance()->GetSubsystem<URuinsQuests>();
 if(!View || !Q) return;
 auto* Screen=CreateWidget<UQuestBoardScreen>(GetWorld()->GetGameInstance(),LoadClass<UQuestBoardScreen>(nullptr,TEXT("/Game/界面/任务/WBP_委托板.WBP_委托板_C")));
 if(!ensure(Screen))return;
 auto Body=Screen->TakeWidget();
 const FString Message = Notice.IsEmpty() ? TEXT("Esc / Tab  返回屋内") : Notice;
 if (auto* LocalMode = GetWorld()->GetAuthGameMode<AQuestHubMode>()) Screen->Open(Q, LocalMode, Message);
 else Screen->OpenForHUD(Q, this, Message);
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 Board=SNew(SRuinsMenuFrame)[Body];
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetOwningPlayerController()){PC->bShowMouseCursor=true;FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);}
}

void ACampHouseHUD::OpenStorage()
{
 auto* Q=GetWorld()->GetGameInstance()->GetSubsystem<URuinsQuests>();
 auto* View=GetWorld()->GetGameViewport();
 if(!View || !Q)return;
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 FStorageView Builder;
 Board=Builder.Make(Q,Q->CampPack,FSimpleDelegate::CreateUObject(this,&ACampHouseHUD::ReturnToHouse));
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetOwningPlayerController()){
  FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);PC->bShowMouseCursor=true;
 }
}



void ACampHouseHUD::ReturnToHouse()
{
    if(Board && GetWorld()->GetGameViewport())GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board.Reset();
    if(auto* PC=GetOwningPlayerController()){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
    // 关闭任何营地界面都通知服务器清理设施授权；之后的资产修改必须重新交互。
    if (auto* Resident = Cast<ACampResident>(GetOwningPawn())) Resident->CloseCampStation();
}

void ACampHouseHUD::OpenStation(ECampStationType Station)
{
    // 表现层路由：交互已由 IInteractable 完成，这里只决定打开哪个界面。
    switch (Station)
    {
    case ECampStationType::Board: ShowBoard(); break;
    case ECampStationType::Craft: OpenCommerce(ECampAction::Craft); break;
    case ECampStationType::Shop: OpenCommerce(ECampAction::Buy); break;
    case ECampStationType::Storage: OpenStorage(); break;
    default: break;
    }
}

void ACampHouseHUD::OpenCommerce(ECampAction Action)
{
    auto* View=GetWorld()->GetGameViewport();
    if(!View)return;
    const TCHAR* Path=Action==ECampAction::Craft?TEXT("/Game/界面/营地/WBP_合成台.WBP_合成台_C"):TEXT("/Game/界面/营地/WBP_商店.WBP_商店_C");
    auto* Screen=CreateWidget<UCampCommerceScreen>(GetWorld()->GetGameInstance(),LoadClass<UCampCommerceScreen>(nullptr,Path));
    if(!Screen){Notice=TEXT("营地界面加载失败");ReturnToHouse();return;}
    auto Body=Screen->TakeWidget();
    Screen->Open(GetWorld()->GetGameInstance()->GetSubsystem<URuinsQuests>(),Action,FSimpleDelegate::CreateUObject(this,&ACampHouseHUD::ReturnToHouse));
    if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board=SNew(SRuinsMenuFrame)[Body];
    View->AddViewportWidgetContent(Board.ToSharedRef(),30);
    if (auto* PC=GetOwningPlayerController()){
        FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);PC->bShowMouseCursor=true;
    }
}

const AQuestHubMode::FConnectedCampPlayer* AQuestHubMode::FindCampPlayer(const FGuid& Credential) const
{
    for (const auto& Entry : ConnectedCampPlayers)
        if (Entry.Key.IsValid() && Entry.Value.Credential == Credential) return &Entry.Value;
    return nullptr;
}

URaidAccountSave* AQuestHubMode::LoadCampAccount(const FGuid& Credential) const
{
    if (const auto* Cached = OnlineCampAccounts.Find(Credential)) return Cached->Get();
    return URaidAccountSave::Load(Credential);
}

void AQuestHubMode::SetCampMatchResponse(const FGuid& Id, const FString& Response)
{
    auto* Entry = CampRequests.Find(Id);
    if (!Entry || Entry->Response == Response) return;
    Entry->Response = Response;
    if (auto* Resident = Entry->Subscriber.Get()) Resident->ClientCampMatchState(Id, Response);
}

void AQuestHubMode::RequestCampMatch(ACampResident* Resident, const FGuid& Id, bool bJoin)
{
    if (!HostsNetworkCamp() || !Resident || !Id.IsValid()) return;
    auto* Controller = Cast<APlayerController>(Resident->GetController());
    const auto* Player = Controller ? ConnectedCampPlayers.Find(Controller) : nullptr;
    if (!Player || Controller->GetPawn() != Resident) return;
    if (auto* Entry = CampRequests.Find(Id))
    {
        if (Entry->Credential != Player->Credential || Entry->Subscriber.Get() != Resident)
        {
            Resident->ClientCampMatchState(Id, TEXT("failed"));
            return;
        }
        if (!bJoin && (Entry->Response == TEXT("queued") || Entry->Response == TEXT("starting")))
        {
            CampQueue.Remove(Id);
            Entry->ExpiresAt = FPlatformTime::Seconds() + 20.;
            SetCampMatchResponse(Id, TEXT("cancelled"));
        }
        else Resident->ClientCampMatchState(Id, Entry->Response);
        return;
    }
    if (!bJoin)
    {
        Resident->ClientCampMatchState(Id, TEXT("cancelled"));
        return;
    }
    if (Player->Station != uint8(ECampStationType::Departure) || !Player->IsNearStation())
    {
        Resident->ClientCampMatchState(Id, TEXT("failed"));
        return;
    }

    auto* Account = LoadCampAccount(Player->Credential);
    if (!Account || !RecoverAccount(*Account, Player->Credential))
    {
        Resident->ClientCampMatchState(Id, TEXT("account_error"));
        return;
    }
    // 已结算的席位可重新排队，其他玩家仍在旧房间中不会占用该席位的配装。
    if (Account->LockedRaid.IsValid() || PendingRaids.ContainsByPredicate([Account](const FPendingRaid& Raid)
        { return !Raid.bDispatched && Raid.Accounts.Contains(Account->AccountId); }))
    {
        Resident->ClientCampMatchState(Id, TEXT("locked"));
        return;
    }
    if (CampRequests.Num() >= 256)
    {
        Resident->ClientCampMatchState(Id, TEXT("busy"));
        return;
    }
    for (const auto& Other : CampRequests)
    {
        if (Other.Value.AccountId == Account->AccountId &&
            (Other.Value.Response == TEXT("queued") || Other.Value.Response == TEXT("starting")))
        {
            Resident->ClientCampMatchState(Id, TEXT("duplicate"));
            return;
        }
    }
    auto& Entry = CampRequests.Add(Id);
    Entry.AccountId = Account->AccountId;
    Entry.Credential = Player->Credential;
    Entry.ExpiresAt = TNumericLimits<double>::Max();
    Entry.Subscriber = Resident;
    CampQueue.Add(Id);
    Resident->ClientCampMatchState(Id, Entry.Response);
}

static FGuid ReadCampCredential(const FString& Options)
{
    FGuid Credential;
    FGuid::ParseExact(UGameplayStatics::ParseOption(Options, TEXT("CampAccount")), EGuidFormats::Digits, Credential);
    return Credential;
}

void AQuestHubMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (HostsNetworkCamp() && ErrorMessage.IsEmpty())
    {
        const FGuid Credential = ReadCampCredential(Options);
        if (!Credential.IsValid() || FindCampPlayer(Credential))
            ErrorMessage = TEXT("营地账号无效或已经登录");
    }
}

FString AQuestHubMode::InitNewPlayer(APlayerController* Controller, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    if (!HostsNetworkCamp()) return Super::InitNewPlayer(Controller, UniqueId, Options, Portal);
    const FGuid Credential = ReadCampCredential(Options);
    auto* Account = LoadCampAccount(Credential);
    if (!Account || FindCampPlayer(Credential)) return TEXT("营地账号无效或已经登录");
    const FString Error = Super::InitNewPlayer(Controller, UniqueId, Options, Portal);
    if (Error.IsEmpty())
    {
        ConnectedCampPlayers.Add(Controller).Credential = Credential;
        OnlineCampAccounts.Add(Credential, Account);
    }
    return Error;
}

bool AQuestHubMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    return AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void AQuestHubMode::Logout(AController* Exiting)
{
    if (auto* Controller = Cast<APlayerController>(Exiting))
    {
        FConnectedCampPlayer Player;
        if (ConnectedCampPlayers.RemoveAndCopyValue(Controller, Player))
        {
            for (auto& Entry : CampRequests)
                if (Entry.Value.Credential == Player.Credential &&
                    (Entry.Value.Response == TEXT("queued") || Entry.Value.Response == TEXT("starting")))
                {
                    Entry.Value.ExpiresAt = FPlatformTime::Seconds();
                    CampQueue.Remove(Entry.Key);
                }
            OnlineCampAccounts.Remove(Player.Credential);
        }
    }
    Super::Logout(Exiting);
}

bool AQuestHubMode::FConnectedCampPlayer::IsNearStation() const
{
    if (!StationActor.IsValid() || !Pawn.IsValid()) return false;
    const FBox Bounds = StationActor->GetComponentsBoundingBox();
    return Bounds.IsValid && Bounds.ComputeSquaredDistanceToPoint(Pawn->GetActorLocation()) <= FMath::Square(240.f);
}

bool AQuestHubMode::AuthorizeCampStation(APlayerController* Controller, const ACampStation* Station)
{
    auto* Player = ConnectedCampPlayers.Find(Controller);
    if (!Player || !Controller->GetPawn() || !Station) return false;
    Player->Station = uint8(Station->StationType);
    Player->StationActor = Station;
    Player->Pawn = Controller->GetPawn();
    return true;
}

bool AQuestHubMode::RememberCampRequest(FConnectedCampPlayer& Player, int32 RequestId)
{
    // 同号请求只处理一次：客户端超时重发必须换新号，避免重复扣材料或重复发奖。
    if (RequestId <= 0 || Player.RecentRequests.Contains(RequestId)) return false;
    Player.RecentRequests.Add(RequestId);
    Player.RecentRequestOrder.Add(RequestId);
    while (Player.RecentRequestOrder.Num() > 64)
    {
        Player.RecentRequests.Remove(Player.RecentRequestOrder[0]);
        Player.RecentRequestOrder.RemoveAt(0);
    }
    return true;
}

bool AQuestHubMode::IsCampOperationAllowed(uint8 Station, const FCampCommandRequest& Request,
    FString& OutError) const
{
    // 规则与迁移前的 HTTP 授权完全一致：设施类型决定可执行的操作。
    const bool bStorage = Station == uint8(ECampStationType::Storage);
    const bool bCraft = Station == uint8(ECampStationType::Craft);
    const bool bShop = Station == uint8(ECampStationType::Shop);
    const bool bCommerce = bCraft || bShop;
    const bool bBoard = Station == uint8(ECampStationType::Board);

    switch (Request.Operation)
    {
    case ECampCommandType::View:
        return true;
    case ECampCommandType::MoveItem:
    case ECampCommandType::DepositAll:
        if (!bStorage) { OutError = TEXT("只能在仓库整理物品"); return false; }
        return true;
    case ECampCommandType::UpgradeFacility:
        if (!bStorage && !bCommerce) { OutError = TEXT("只有仓库、合成台和商店可以升级"); return false; }
        {
            const uint8 Expected = bStorage ? uint8(ECampFacility::Storage) :
                bCraft ? uint8(ECampFacility::Craft) : uint8(ECampFacility::Shop);
            if (Request.Facility != Expected) { OutError = TEXT("升级设施与当前工作台不符"); return false; }
        }
        return true;
    case ECampCommandType::CampOrder:
        if (!bCommerce) { OutError = TEXT("只能在合成台或商店交易"); return false; }
        if (bCraft && Request.OrderAction != uint8(ECampAction::Craft))
        { OutError = TEXT("合成台只能合成"); return false; }
        if (bShop && Request.OrderAction == uint8(ECampAction::Craft))
        { OutError = TEXT("商店不支持合成"); return false; }
        return true;
    case ECampCommandType::AcceptQuest:
    case ECampCommandType::AbandonQuest:
    case ECampCommandType::DeliverQuest:
        if (!bBoard) { OutError = TEXT("只能在委托板处理委托"); return false; }
        return true;
    default:
        OutError = TEXT("未知的营地操作");
        return false;
    }
}

FCampCommandResponse AQuestHubMode::HandleCampCommand(APlayerController* Controller,
    const FCampCommandRequest& Request)
{
    FCampCommandResponse Response;
    Response.RequestId = Request.RequestId;
    Response.Operation = Request.Operation;

    auto* Player = Controller ? ConnectedCampPlayers.Find(Controller) : nullptr;
    if (!HostsNetworkCamp() || !Controller || !Player || !Controller->GetPawn())
    {
        Response.Error = TEXT("营地连接无效，请重新进入营地");
        return Response;
    }
    if (!RememberCampRequest(*Player, Request.RequestId))
    {
        Response.Error = TEXT("重复的营地请求已被忽略");
        return Response;
    }
    if (Request.Operation == ECampCommandType::CloseStation)
    {
        CloseCampFacility(Controller);
        Response.bSuccess = true;
        return Response;
    }
    if (Request.Operation == ECampCommandType::ClaimRaidResult)
        return HandleRaidClaim(Controller, Request.Claim, Request.RequestId);

    auto* Account = LoadCampAccount(Player->Credential);
    if (!Account || !RecoverAccount(*Account, Player->Credential))
    {
        Response.Error = TEXT("营地账号数据不可用");
        return Response;
    }
    // 离开设施或走远后不能再修改资产；服务器每次都用自己记录的设施状态复验。
    if (Request.Operation != ECampCommandType::View && !Player->IsNearStation())
    {
        Response.Error = TEXT("距离设施过远，请靠近后重试");
        return Response;
    }
    FString Error;
    if (!IsCampOperationAllowed(Player->Station, Request, Error))
    {
        Response.Error = Error;
        return Response;
    }
    // 迁移期适配器：强类型 RPC 请求转换为现有 RunCampCommand 的命令参数，
    // 底层存档、交易和背包算法保持原样。
    TArray<FString> Args;
    if (!CampCommandToLegacyArgs(Request, Args, Error))
    {
        Response.Error = Error;
        return Response;
    }
    FRaidCampSnapshot Snapshot;
    if (!Account->RunCampCommand(Player->Credential, GetGameInstance(), Args, Snapshot))
    {
        Response.Error = TEXT("营地业务处理失败");
        return Response;
    }
    Response.bSuccess = Snapshot.Issue.IsEmpty();
    Response.Error = Snapshot.Issue;
    Response.bHasSnapshot = true;
    CampSnapshotToNetwork(Snapshot, Response.Snapshot);
    return Response;
}

FCampCommandResponse AQuestHubMode::HandleRaidClaim(APlayerController* Controller,
    const FString& Claim, int32 RequestId)
{
    FCampCommandResponse Response;
    Response.RequestId = RequestId;
    Response.Operation = ECampCommandType::ClaimRaidResult;
    Response.Claim = Claim;

    auto* Player = Controller ? ConnectedCampPlayers.Find(Controller) : nullptr;
    if (!HostsNetworkCamp() || !Player)
    {
        Response.Error = TEXT("营地连接无效");
        return Response;
    }

    TArray<FString> Parts;
    Claim.ParseIntoArray(Parts, TEXT("|"), false);
    FGuid Raid, TicketId;
    if (Parts.Num() != 3 || !FGuid::ParseExact(Parts[0], EGuidFormats::Digits, Raid) ||
        Parts[1].Len() != 1 || !Parts[1].IsNumeric() ||
        !FGuid::ParseExact(Parts[2], EGuidFormats::Digits, TicketId))
    {
        Response.Error = TEXT("结算凭证无效");
        return Response;
    }
    const FString Ticket = Parts[2];
    const int32 Seat = FCString::Atoi(*Parts[1]);
    if (Seat < 0 || Seat >= 3)
    {
        Response.Error = TEXT("结算席位无效");
        return Response;
    }

    auto* Account = LoadCampAccount(Player->Credential);
    if (!Account)
    {
        Response.Error = TEXT("营地账号数据不可用");
        return Response;
    }
    // 断线或大厅重启后先按持久化的配装锁恢复，再查结算记录。
    if (Account->LockedRaid == Raid && !RecoverAccount(*Account, Player->Credential))
    {
        Response.Error = TEXT("pending");
        return Response;
    }
    const auto* Receipt = URaidExtractionReceipt::Load(Raid, Seat);
    if (!Receipt || Receipt->ClaimTicket != Ticket)
    {
        Response.Error = TEXT("pending");
        return Response;
    }
    if (Receipt->AccountId.IsValid())
    {
        if (Account->AccountId != Receipt->AccountId)
        {
            Response.Error = TEXT("结算记录不属于当前账号");
            return Response;
        }
        // ApplyResult 自带幂等键：重复领取只返回成功，不会再次发放资产。
        if (!Account->ApplyResult(Player->Credential, *Receipt))
        {
            Response.Error = TEXT("pending");
            return Response;
        }
    }
    Response.bSettled = true;
    Response.bSuccess = true;
    if (Receipt->Outcome == uint8(EExtractionResult::Extracted))
        for (const auto& Item : Receipt->ExtractedItems)
        {
            Response.ClaimItems.Add(Item.ItemID);
            Response.ClaimCounts.Add(Item.StackCount);
        }
    return Response;
}

bool AQuestHubMode::OpenCampFacility(ACampResident* Resident, const ACampStation* Station,
    FCampCommandResponse& OutResponse)
{
    OutResponse = FCampCommandResponse();
    OutResponse.Operation = ECampCommandType::OpenStation;

    auto* Controller = Resident ? Cast<APlayerController>(Resident->GetController()) : nullptr;
    if (!HostsNetworkCamp() || !Controller || !Station || Controller->GetPawn() != Resident)
    {
        OutResponse.Error = TEXT("营地服务器未启用联机设施");
        return false;
    }
    auto* Player = ConnectedCampPlayers.Find(Controller);
    if (!Player)
    {
        OutResponse.Error = TEXT("营地连接无效");
        return false;
    }
    // 授权记录必须指向当前交互的设施，并且服务器重新校验玩家仍在设施附近。
    if (!AuthorizeCampStation(Controller, Station) || !Player->IsNearStation())
    {
        OutResponse.Error = TEXT("距离设施过远，请靠近后重试");
        return false;
    }
    OutResponse.Station = uint8(Station->StationType);
    if (Station->StationType == ECampStationType::Departure)
    {
        // 出发入口继续复用现有匹配 RPC，这里只完成设施授权。
        OutResponse.bSuccess = true;
        return true;
    }

    auto* Account = LoadCampAccount(Player->Credential);
    FRaidCampSnapshot Snapshot;
    TArray<FString> View = {TEXT("view")};
    if (!Account || !RecoverAccount(*Account, Player->Credential) ||
        !Account->RunCampCommand(Player->Credential, GetGameInstance(), View, Snapshot))
    {
        OutResponse.Error = TEXT("营地数据读取失败");
        return false;
    }
    // 设施授权与初始数据合并为一次往返：客户端先应用快照再创建界面。
    OutResponse.bSuccess = true;
    OutResponse.bHasSnapshot = true;
    CampSnapshotToNetwork(Snapshot, OutResponse.Snapshot);
    return true;
}

void AQuestHubMode::CloseCampFacility(APlayerController* Controller)
{
    auto* Player = Controller ? ConnectedCampPlayers.Find(Controller) : nullptr;
    if (!Player) return;
    Player->Station = MAX_uint8;
    Player->StationActor.Reset();
    Player->Pawn.Reset();
}

void AQuestHubMode::BeginPlay()
{
    Super::BeginPlay();
    if (HostsNetworkCamp())
    {
        StartCampEndpoint();
        GetWorldTimerManager().SetTimer(MatchTimer, this, &AQuestHubMode::UpdateMatchmaking, .25f, true);
    }
    ReturnToHouse();
}

void AQuestHubMode::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(MatchTimer);
    if (CampRouter && CampRoute) CampRouter->UnbindRoute(CampRoute);
    for (FPendingRaid& Raid : PendingRaids)
    {
        // 已发入场地址的遗迹仍由自身管理，营地进程退出时只释放本进程的句柄。
        if (Raid.bDispatched)
        {
            if (Raid.Process.IsValid()) FPlatformProcess::CloseProc(Raid.Process);
        }
        else CloseRaid(Raid);
    }
    Super::EndPlay(Reason);
}

void AQuestHubMode::CloseRaid(FPendingRaid& Raid)
{
    if (Raid.Process.IsValid())
    {
        if (FPlatformProcess::IsProcRunning(Raid.Process)) FPlatformProcess::TerminateProc(Raid.Process);
        FPlatformProcess::CloseProc(Raid.Process);
    }
    auto& Files = IFileManager::Get();
    if (!Raid.ReadyPath.IsEmpty())
    {
        Files.Delete(*Raid.ReadyPath, false, true);
        Files.Delete(*(Raid.ReadyPath + TEXT(".owner")), false, true);
        // 已开局标记保留，用于大厅重启后辨别能否返还配装。
        for (int32 Seat = 0; Seat < Raid.Accounts.Num(); ++Seat)
            Files.Delete(*(Raid.ReadyPath + FString::Printf(TEXT(".loadout%d"), Seat)), false, true);
    }
}

bool AQuestHubMode::LaunchRaid(FPendingRaid& Raid)
{
    FString Executable = FPaths::Combine(FPaths::ProjectDir(), TEXT("Windows"), TEXT("wangyiServer.exe"));
    FParse::Value(FCommandLine::Get(), TEXT("RaidServerExe="), Executable);
    Executable = FPaths::ConvertRelativePathToFull(Executable);
    if (!FPaths::FileExists(Executable)) return false;

    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MatchRooms"));
    IFileManager::Get().MakeDirectory(*Folder, true);
    Raid.ReadyPath = Folder / (Raid.Id.ToString(EGuidFormats::Digits) + TEXT(".ready"));
    FString EditorProject;
    FParse::Value(FCommandLine::Get(), TEXT("RaidServerProject="), EditorProject);
    const FString Prefix = EditorProject.IsEmpty() ? FString() :
        FString::Printf(TEXT("\"%s\" "), *FPaths::ConvertRelativePathToFull(EditorProject));
    const int32 PlayerCount = FMath::Clamp(Raid.PlayerCount, 1, 3);
    FString TicketArgs;
    static const TCHAR* TicketNames[] = { TEXT("A"), TEXT("B"), TEXT("C") };
    for (int32 Seat = 0; Seat < PlayerCount && Raid.Tickets.IsValidIndex(Seat); ++Seat)
        TicketArgs += FString::Printf(TEXT(" -RaidTicket%s=%s"), TicketNames[Seat], *Raid.Tickets[Seat]);
    const bool bListenHost = GetNetMode() == NM_ListenServer && HostsNetworkCamp();
    FString Arguments = Prefix + FString::Printf(
        TEXT("\"/Game/地图/遗迹/L_遗迹总图%s?game=/Script/wangyi.MatchedRaidGameMode\" %s -port=%d -unattended -nosound -nullrhi -RaidReady=\"%s\" -RaidPlayerCount=%d%s -RaidId=%s -ini:Game:[/Script/wangyi.RuinsQuests]:ProfileSlot=Match_%s"),
        bListenHost ? TEXT("?listen") : TEXT(""), bListenHost ? TEXT("-RaidHost -NoSplash") : TEXT("-server"),
        Raid.Port, *Raid.ReadyPath, PlayerCount, *TicketArgs, *Raid.Id.ToString(EGuidFormats::Digits), *Raid.Id.ToString(EGuidFormats::Digits));
    if (bListenHost)
    {
        FString BindIP;
        if (FParse::Value(FCommandLine::Get(), TEXT("MULTIHOME="), BindIP) && !BindIP.IsEmpty())
            Arguments += TEXT(" -MULTIHOME=") + BindIP;
    }
    for (int32 Seat = 0; Seat < Raid.Accounts.Num(); ++Seat)
    {
        if (!Raid.Accounts[Seat].IsValid()) continue;
        const FGuid& Credential = Raid.AccountCredentials[Seat];
        auto* Account = LoadCampAccount(Credential);
        FRaidCampSnapshot Snapshot;
        if (!Account || !Account->LockPack(Credential, GetGameInstance(), Raid.Id, Seat, Raid.Tickets[Seat], Snapshot)) return false;
        FString Json;
        const FString Path = Raid.ReadyPath + FString::Printf(TEXT(".loadout%d"), Seat);
        if (!FJsonObjectConverter::UStructToJsonObjectString(Snapshot, Json) ||
            !FFileHelper::SaveStringToFile(Json, *Path)) return false;
        Arguments += FString::Printf(TEXT(" -RaidAccount%d=%s"), Seat,
            *Raid.Accounts[Seat].ToString(EGuidFormats::Digits));
    }
    if (!EditorProject.IsEmpty())
        Arguments += FString::Printf(TEXT(" -abslog=\"%s\""), *(Raid.ReadyPath + TEXT(".log")));
    Raid.Process = FPlatformProcess::CreateProc(*Executable, *Arguments, true, true, false, nullptr, 0, nullptr, nullptr);
    return Raid.Process.IsValid();
}

bool AQuestHubMode::StartRaid(FPendingRaid& Raid)
{
    Raid.PlayerCount = FMath::Clamp(Raid.PlayerCount > 0 ? Raid.PlayerCount : RaidPlayerCount, 1, 3);
    for (int32 Seat = 0; Seat < Raid.PlayerCount; ++Seat)
        Raid.Tickets.Add(FGuid::NewGuid().ToString(EGuidFormats::Digits));
    int32 BasePort = 7800;
    FParse::Value(FCommandLine::Get(), TEXT("RaidRoomBasePort="), BasePort);
    if (BasePort < 1 || BasePort > 65504) return false;
    for (int32 Port = BasePort; Port < BasePort+32; ++Port)
    {
        if (!PendingRaids.ContainsByPredicate([Port](const FPendingRaid& Existing){return Existing.Port==Port;}))
        {
            Raid.Port = Port;
            break;
        }
    }
    Raid.Deadline = FPlatformTime::Seconds()+120.;
    return Raid.Port != 0 && LaunchRaid(Raid);
}

void AQuestHubMode::UpdateMatchmaking()
{
    const double Now = FPlatformTime::Seconds();
    // 倒序处理房间，回收时可以安全地交换移除。
    for (int32 Index=PendingRaids.Num()-1; Index>=0; --Index)
    {
        auto& Raid = PendingRaids[Index];
        const bool bExited = !Raid.Process.IsValid() || !FPlatformProcess::IsProcRunning(Raid.Process);
        if (bExited || (!Raid.bDispatched && (Now >= Raid.Deadline ||
            Raid.CampRequests.ContainsByPredicate([this, Now](const FGuid& Id)
            {
                const auto* Request = CampRequests.Find(Id);
                return !Request || Request->ExpiresAt <= Now || Request->Response == TEXT("cancelled");
            }))))
        {
            for (const FGuid& Id : Raid.CampRequests)
                if (auto* Request = CampRequests.Find(Id); Request && Request->Response != TEXT("cancelled"))
                {
                    if (Request->Response != TEXT("failed")) Request->ExpiresAt = Now + 20.;
                    SetCampMatchResponse(Id, TEXT("failed"));
                }
            if (!bExited && Raid.Process.IsValid())
            {
                FPlatformProcess::TerminateProc(Raid.Process);
                if (FPlatformProcess::IsProcRunning(Raid.Process)) continue;
            }
            bool bRecovered = true;
            for (const FGuid& Credential : Raid.AccountCredentials)
            {
                if (!Credential.IsValid()) continue;
                auto* Account = LoadCampAccount(Credential);
                bRecovered &= Account && Account->RecoverPack(Credential, true, true);
            }
            if (!bRecovered) continue;
            if (bExited && Raid.bDispatched)
            {
                // 已开局但子服异常退出时，不在这里伪造 TimedOut 凭据。
                // 没有可靠事务/结算记录时由 RecoverPack 保留锁并标记 RecoveryPending，
                // 避免覆盖当前资产或把不确定状态当成已结算。
                const bool bCommittedStart = FPaths::FileExists(Raid.ReadyPath + TEXT(".started"));
                if (!bCommittedStart)
                {
                    UE_LOG(LogTemp, Display, TEXT("Raid 未正式开局即退出，配装由 RecoverPack 退回：%s"),
                        *Raid.Id.ToString(EGuidFormats::Digits));
                }
                else
                {
                    UE_LOG(LogTemp, Warning, TEXT("Raid 已开局但子服异常退出，保留待恢复状态，不生成 TimedOut 结算：%s"),
                        *Raid.Id.ToString(EGuidFormats::Digits));
                }
            }
            CloseRaid(Raid);
            PendingRaids.RemoveAtSwap(Index);
            continue;
        }
        if (Raid.bDispatched || !FPaths::FileExists(Raid.ReadyPath)) continue;
        // UE 可能在目标端口已被占用时改用后续端口。
        FString Ready, PortText;
        if (!FFileHelper::LoadFileToString(Ready, *Raid.ReadyPath) ||
            !Ready.Split(TEXT("|"), nullptr, &PortText) || !Ready.StartsWith(TEXT("READY|")) ||
            !PortText.IsNumeric()) continue;
        const int32 BoundPort = FCString::Atoi(*PortText);
        if (BoundPort < 1 || BoundPort > 65535) continue;
        Raid.Port = BoundPort;
        Raid.bDispatched = true;
        FString Host = TEXT("127.0.0.1");
        FParse::Value(FCommandLine::Get(), TEXT("RaidPublicHost="), Host);
        for (int32 Seat = 0; Seat < Raid.CampRequests.Num(); ++Seat)
        {
            auto& Request = CampRequests.FindChecked(Raid.CampRequests[Seat]);
            Request.ExpiresAt = Now + 90.;
            SetCampMatchResponse(Raid.CampRequests[Seat], FString::Printf(TEXT("ready|%s:%d?RaidTicket=%s|%s|%d|%s"),
                *Host, Raid.Port, *Raid.Tickets[Seat], *Raid.Id.ToString(EGuidFormats::Digits), Seat, *Raid.Tickets[Seat]));
        }
    }

    MatchPrivateCamps(Now);
}

bool AQuestHubMode::RecoverAccount(URaidAccountSave& Account, const FGuid& Credential) const
{
    const bool bRoomManaged = PendingRaids.ContainsByPredicate([&Account](const FPendingRaid& Raid)
    {
        return Raid.Id == Account.LockedRaid;
    });
    return Account.RecoverPack(Credential, bRoomManaged);
}

void AQuestHubMode::StartCampEndpoint()
{
    if (!HostsNetworkCamp()) return;
    int32 Port = 7790;
    FParse::Value(FCommandLine::Get(), TEXT("RaidMatchPort="), Port);
    if (Port < 1 || Port > 65535) return;

    auto& HttpServer = FHttpServerModule::Get();
    HttpServer.StartAllListeners();
    CampRouter = HttpServer.GetHttpRouter(Port, true);
    if (!CampRouter)
    {
        UE_LOG(LogTemp, Error, TEXT("私人营地匹配服务无法监听端口 %d"), Port);
        return;
    }

    CampRoute = CampRouter->BindRoute(FHttpPath(TEXT("/raid/match")), EHttpServerRequestVerbs::VERB_POST,
        FHttpRequestHandler::CreateWeakLambda(this, [this](const FHttpServerRequest& Request, const FHttpResultCallback& Complete)
    {
        check(IsInGameThread());
        auto Reply = [&Complete](const FString& Text)
        {
            Complete(FHttpServerResponse::Create(Text, TEXT("text/plain")));
            return true;
        };
        if (Request.Body.Num() < 8 || Request.Body.Num() > 112) return Reply(TEXT("invalid"));
        const FUTF8ToTCHAR Body(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
        const FString Message(Body.Length(), Body.Get());
        // 营地业务（快照、仓库、交易、委托、结算领取）已迁移到 UE RPC：
        // 这里只保留建立游戏连接之前的账号注册，旧客户端的营地 HTTP 请求会收到明确拒绝。
        if (Message.StartsWith(TEXT("camp|")) || Message.StartsWith(TEXT("claim|")))
            return Reply(TEXT("rpc-required"));
        if (Message == TEXT("register"))
        {
            FGuid Credential;
            return Reply(URaidAccountSave::Create(Credential)
                ? TEXT("registered|") + Credential.ToString(EGuidFormats::Digits) : TEXT("unavailable"));
        }
        return Reply(TEXT("invalid"));
    }));
    if (CampRoute) UE_LOG(LogTemp, Display, TEXT("营地账号注册服务已启动，端口 %d（营地业务使用 UE RPC）"), Port);
}

void AQuestHubMode::MatchPrivateCamps(double Now)
{
    for (auto It = CampRequests.CreateIterator(); It; ++It)
        if (It.Value().ExpiresAt <= Now) It.RemoveCurrent();
    CampQueue.RemoveAll([this](const FGuid& Id){ return !CampRequests.Contains(Id); });
    const int32 Count = FMath::Clamp(RaidPlayerCount, 1, 3);
    if (CampQueue.Num() < Count || PendingRaids.Num() >= 32) return;

    FPendingRaid Raid;
    Raid.PlayerCount = Count;
    Raid.Id = FGuid::NewGuid();
    for (int32 Index = 0; Index < Count; ++Index) Raid.CampRequests.Add(CampQueue[Index]);
    for (const FGuid& Request : Raid.CampRequests)
    {
        const auto& Entry = CampRequests.FindChecked(Request);
        Raid.Accounts.Add(Entry.AccountId);
        Raid.AccountCredentials.Add(Entry.Credential);
    }
    CampQueue.RemoveAt(0, Count);
    if (!StartRaid(Raid))
    {
        for (const FGuid& Id : Raid.CampRequests)
        {
            CampRequests.FindChecked(Id).ExpiresAt = Now + 20.;
            SetCampMatchResponse(Id, TEXT("failed"));
        }
        PendingRaids.Add(MoveTemp(Raid));
        return;
    }
    for (const FGuid& Id : Raid.CampRequests) SetCampMatchResponse(Id, TEXT("starting"));
    PendingRaids.Add(MoveTemp(Raid));
}
