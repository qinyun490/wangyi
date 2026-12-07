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
    if (!Account || !RecoverAccount(*Account, Player->Credential) || Account->LockedRaid.IsValid() ||
        CampRequests.Num() >= 256 || PendingRaids.ContainsByPredicate([Account](const FPendingRaid& Raid)
        { return Raid.Accounts.Contains(Account->AccountId); }))
    {
        Resident->ClientCampMatchState(Id, TEXT("busy"));
        return;
    }
    for (const auto& Other : CampRequests)
    {
        if (Other.Value.AccountId == Account->AccountId &&
            (Other.Value.Response == TEXT("queued") || Other.Value.Response == TEXT("starting")))
        {
            Resident->ClientCampMatchState(Id, TEXT("busy"));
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
    FString Arguments = Prefix + FString::Printf(
        TEXT("\"/Game/地图/遗迹/L_遗迹总图?game=/Script/wangyi.MatchedRaidGameMode\" -server -port=%d -unattended -nosound -nullrhi -RaidReady=\"%s\" -RaidTicketA=%s -RaidTicketB=%s -RaidTicketC=%s -RaidId=%s -ini:Game:[/Script/wangyi.RuinsQuests]:ProfileSlot=Match_%s"),
        Raid.Port, *Raid.ReadyPath, *Raid.Tickets[0], *Raid.Tickets[1], *Raid.Tickets[2], *Raid.Id.ToString(EGuidFormats::Digits), *Raid.Id.ToString(EGuidFormats::Digits));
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
    for (int32 Seat = 0; Seat < 3; ++Seat)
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
                bool bSettled = true;
                for (int32 Seat = 0; Seat < Raid.CampRequests.Num(); ++Seat)
                {
                    if (URaidExtractionReceipt::Load(Raid.Id, Seat)) continue;
                    auto* Receipt = NewObject<URaidExtractionReceipt>();
                    Receipt->RaidId = Raid.Id;
                    Receipt->Seat = Seat;
                    if (Raid.Accounts.IsValidIndex(Seat)) Receipt->AccountId = Raid.Accounts[Seat];
                    Receipt->ClaimTicket = Raid.Tickets[Seat];
                    Receipt->Outcome = uint8(EExtractionResult::TimedOut);
                    bSettled &= Receipt->SaveOnce();
                }
                if (!bSettled) continue;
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
    if (GetNetMode() != NM_DedicatedServer) return;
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
        if (Request.Body.Num() < 8 || Request.Body.Num() > 512) return Reply(TEXT("invalid"));
        const FUTF8ToTCHAR Body(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
        const FString Message(Body.Length(), Body.Get());
        if (Message.StartsWith(TEXT("camp|")))
        {
            TArray<FString> Parts;
            Message.ParseIntoArray(Parts, TEXT("|"), false);
            FGuid Credential;
            if (Parts.Num() < 3 || !FGuid::ParseExact(Parts[1], EGuidFormats::Digits, Credential))
                return Reply(TEXT("unauthorized"));
            auto* Account = LoadCampAccount(Credential);
            if (!Account) return Reply(TEXT("unauthorized"));
            if (!RecoverAccount(*Account, Credential)) return Reply(TEXT("unavailable"));
            if (HostsNetworkCamp())
            {
                const auto* Player = FindCampPlayer(Credential);
                if (!Player) return Reply(TEXT("unauthorized"));
                const FString& Op = Parts[2];
                const uint8 Station = Player->Station;
                const bool bStorage = Station == uint8(ECampStationType::Storage);
                const bool bCommerce = Station == uint8(ECampStationType::Craft) || Station == uint8(ECampStationType::Shop);
                const bool bBoard = Station == uint8(ECampStationType::Board);
                if (Op != TEXT("view") &&
                    (!Player->IsNearStation() || !((bStorage && (Op == TEXT("move") || Op == TEXT("deposit"))) ||
                      ((bStorage || bCommerce) && Op == TEXT("upgrade")) ||
                      (bCommerce && Op == TEXT("order")) ||
                      (bBoard && (Op == TEXT("accept") || Op == TEXT("abandon") || Op == TEXT("deliver"))))))
                    return Reply(TEXT("unauthorized"));
                int32 Type = INDEX_NONE;
                if ((Op == TEXT("order") || Op == TEXT("upgrade")) &&
                    (Parts.Num() < 5 || !LexTryParseString(Type, *Parts[4]) ||
                     (Op == TEXT("order") && (Station == uint8(ECampStationType::Craft) ? Type != 0 : (Type != 1 && Type != 2))) ||
                     (Op == TEXT("upgrade") && Type != (bStorage ? 2 : Station == uint8(ECampStationType::Craft) ? 1 : 0))))
                    return Reply(TEXT("unauthorized"));
            }
            FRaidCampSnapshot Snapshot;
            FString Json;
            if (!Account->RunCampCommand(Credential, GetGameInstance(), MakeArrayView(Parts).RightChop(2), Snapshot) ||
                !FJsonObjectConverter::UStructToJsonObjectString(Snapshot, Json)) return Reply(TEXT("unavailable"));
            Complete(FHttpServerResponse::Create(Json, TEXT("application/json")));
            return true;
        }
        if (Request.Body.Num() > 112) return Reply(TEXT("invalid"));
        if (Message == TEXT("register"))
        {
            FGuid Credential;
            return Reply(URaidAccountSave::Create(Credential)
                ? TEXT("registered|") + Credential.ToString(EGuidFormats::Digits) : TEXT("unavailable"));
        }
        if (Message.StartsWith(TEXT("claim|")))
        {
            TArray<FString> Parts;
            Message.ParseIntoArray(Parts, TEXT("|"), false);
            FGuid Raid, Ticket;
            if ((Parts.Num() != 4 && Parts.Num() != 5) || !FGuid::ParseExact(Parts[1], EGuidFormats::Digits, Raid) ||
                Parts[2].Len() != 1 || !Parts[2].IsNumeric() ||
                !FGuid::ParseExact(Parts[3], EGuidFormats::Digits, Ticket)) return Reply(TEXT("invalid"));
            URaidAccountSave* Account = nullptr;
            FGuid Credential;
            if (Parts.Num() == 5)
            {
                if (!FGuid::ParseExact(Parts[4], EGuidFormats::Digits, Credential) ||
                    !(Account = LoadCampAccount(Credential))) return Reply(TEXT("unauthorized"));
                if (Account->LockedRaid == Raid && !RecoverAccount(*Account, Credential))
                    return Reply(TEXT("pending"));
            }
            const auto* Receipt = URaidExtractionReceipt::Load(Raid, FCString::Atoi(*Parts[2]));
            if (!Receipt || Receipt->ClaimTicket != Parts[3]) return Reply(TEXT("pending"));
            if (Receipt->AccountId.IsValid())
            {
                if (!Account || Account->AccountId != Receipt->AccountId) return Reply(TEXT("unauthorized"));
                if (!Account->ApplyResult(Credential, *Receipt)) return Reply(TEXT("pending"));
            }
            FString Result = TEXT("settled");
            if (Receipt->Outcome == uint8(EExtractionResult::Extracted))
                for (const auto& Item : Receipt->ExtractedItems)
                    Result += FString::Printf(TEXT("|%s:%d"), *Item.ItemID.ToString(), Item.StackCount);
            return Reply(Result);
        }
        return Reply(TEXT("invalid"));
    }));
    if (CampRoute) UE_LOG(LogTemp, Display, TEXT("私人营地匹配服务已启动，端口 %d"), Port);
}

void AQuestHubMode::MatchPrivateCamps(double Now)
{
    for (auto It = CampRequests.CreateIterator(); It; ++It)
        if (It.Value().ExpiresAt <= Now) It.RemoveCurrent();
    CampQueue.RemoveAll([this](const FGuid& Id){ return !CampRequests.Contains(Id); });
    if (CampQueue.Num() < 3 || PendingRaids.Num() >= 32) return;

    FPendingRaid Raid;
    Raid.Id = FGuid::NewGuid();
    Raid.CampRequests = {CampQueue[0], CampQueue[1], CampQueue[2]};
    for (const FGuid& Request : Raid.CampRequests)
    {
        const auto& Entry = CampRequests.FindChecked(Request);
        Raid.Accounts.Add(Entry.AccountId);
        Raid.AccountCredentials.Add(Entry.Credential);
    }
    CampQueue.RemoveAt(0, 3);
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
