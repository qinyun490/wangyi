#include "Game/MatchedRaidGameMode.h"
#include "Game/QuestHubMode.h"
#include "Gameplay/RaidDesign.h"
#include "Game/RaidExtractionReceipt.h"
#include "Game/RaidAccountSave.h"
#include "Game/RuinsGridMap.h"
#include "JsonObjectConverter.h"

#include "Engine/NetDriver.h"
#include "Engine/NetConnection.h"
#include "Engine/LevelStreaming.h"
#include "GameFramework/PlayerStart.h"
#include "Components/CapsuleComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "EngineUtils.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

AMatchedRaidGameMode::AMatchedRaidGameMode()
{
    PlayerControllerClass = AMatchedRaidPlayerController::StaticClass();
}

void AMatchedRaidPlayerController::PawnLeavingGame()
{
    auto* Mode = GetWorld()->GetAuthGameMode<AMatchedRaidGameMode>();
    if (!Mode || !Mode->RetainDisconnectedPawn(this)) Super::PawnLeavingGame();
}

bool AMatchedRaidGameMode::RetainDisconnectedPawn(APlayerController* Controller)
{
    auto* Pawn = Cast<ARuinsMapCharacter>(Controller->GetPawn());
    if (!Pawn || !IsActiveRaidPlayer(Pawn)) return false;
    auto* Participant = Participants.FindByPredicate([Pawn](const FParticipant& Entry)
    {
        return Entry.Pawn.Get() == Pawn;
    });
    Participant->ReconnectDeadline = FPlatformTime::Seconds() + 45.;
    Participant->ExitProgress = 0.f;
    Pawn->GetCharacterMovement()->StopMovementImmediately();
    Controller->UnPossess();
    return true;
}

int32 AMatchedRaidGameMode::FindReconnectSeat(const FString& Credential) const
{
    if (!IsRunning() || Credential.IsEmpty()) return INDEX_NONE;
    const int32* Seat = SeatByTicket.Find(Credential);
    if (!Seat) return INDEX_NONE;
    for (const auto& Reservation : SeatByController)
        if (Reservation.Value == *Seat && Reservation.Key.IsValid()) return INDEX_NONE;
    const double Now = FPlatformTime::Seconds();
    for (const auto& Entry : Participants)
        if (Entry.Seat == *Seat && Entry.ReconnectDeadline > Now &&
            Entry.Pawn.IsValid() && !Entry.Pawn->GetController() && IsActiveRaidPlayer(Entry.Pawn.Get()))
            return *Seat;
    return INDEX_NONE;
}

void AMatchedRaidGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
    if (const int32* Seat = SeatByController.Find(NewPlayer))
    {
        for (auto& Entry : Participants)
        {
            if (Entry.Seat != *Seat || Entry.ReconnectDeadline <= FPlatformTime::Seconds() ||
                !Entry.Pawn.IsValid() || Entry.Pawn->GetController() || !IsActiveRaidPlayer(Entry.Pawn.Get())) continue;
            NewPlayer->Possess(Entry.Pawn.Get());
            if (NewPlayer->GetPawn() == Entry.Pawn.Get())
            {
                Entry.ReconnectDeadline = 0.;
                Entry.Pawn->SetNetworkRaidPlayerCount(RaidPlayerCount);
                // 重连使用新的请求会话，旧会话的迟到/重放请求不能在新会话执行。
                Entry.Pawn->BeginRaidRequestSession(++NextRequestSessionId);
                Entry.Pawn->SetNetworkRaidStatus(Remaining, 0.f, bExitOpen, uint8(Entry.Outcome));
                Entry.Pawn->ForceNetUpdate();
            }
            return;
        }
    }
    if (!IsRunning() && SeatByController.Contains(NewPlayer))
        PendingSpawns.Add(NewPlayer);
}

void AMatchedRaidGameMode::BeginPlay()
{
    Super::BeginPlay();
    int32 RequestedPlayers = 3;
    FParse::Value(FCommandLine::Get(), TEXT("RaidPlayerCount="), RequestedPlayers);
    RaidPlayerCount = FMath::Clamp(RequestedPlayers, 1, 3);
    FString TicketA, TicketB, TicketC, ReadyPath, RaidIdText;
    FParse::Value(FCommandLine::Get(), TEXT("RaidId="), RaidIdText);
    if (!FGuid::ParseExact(RaidIdText, EGuidFormats::Digits, RaidId))
        RaidId = FGuid::NewGuid();
    FParse::Value(FCommandLine::Get(), TEXT("RaidTicketA="), TicketA);
    FParse::Value(FCommandLine::Get(), TEXT("RaidTicketB="), TicketB);
    FParse::Value(FCommandLine::Get(), TEXT("RaidTicketC="), TicketC);
    FParse::Value(FCommandLine::Get(), TEXT("RaidReady="), ReadyPath);
    UNetDriver* Driver = GetWorld()->GetNetDriver();
    TArray<FString> Tickets = {TicketA, TicketB, TicketC};
    for (int32 Seat = 0; Seat < RaidPlayerCount; ++Seat)
        if (Tickets[Seat].IsEmpty()) { UE_LOG(LogTemp, Error, TEXT("Matched raid ticket missing for seat %d"), Seat); FPlatformMisc::RequestExit(false); return; }
    for (int32 A = 0; A < RaidPlayerCount; ++A)
        for (int32 B = A + 1; B < RaidPlayerCount; ++B)
            if (Tickets[A] == Tickets[B]) { UE_LOG(LogTemp, Error, TEXT("Matched raid duplicate ticket")); FPlatformMisc::RequestExit(false); return; }
    if (!URaidLocalPlayer::IsRoomHost(GetNetMode()) || !Driver || ReadyPath.IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("Matched raid could not initialize admission"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    TicketsBySeat.Reset();
    AccountsBySeat.SetNum(RaidPlayerCount);
    for (int32 Seat = 0; Seat < RaidPlayerCount; ++Seat)
    {
        TicketsBySeat.Add(Tickets[Seat]);
        AvailableTickets.Add(Tickets[Seat]);
        SeatByTicket.Add(Tickets[Seat], Seat);
        const FString Key = FString::Printf(TEXT("RaidAccount%d="), Seat);
        FString Account;
        if (FParse::Value(FCommandLine::Get(), *Key, Account))
            FGuid::ParseExact(Account, EGuidFormats::Digits, AccountsBySeat[Seat]);
    }
    ReadyFile = ReadyPath;
    const FString ProcessIdText = FString::Printf(TEXT("%u"), FPlatformProcess::GetCurrentProcessId());
    if (!FFileHelper::SaveStringToFile(ProcessIdText, *(ReadyPath + TEXT(".owner"))) ||
        FPaths::FileExists(ReadyPath + TEXT(".retired")))
    {
        FPlatformMisc::RequestExit(false);
        return;
    }
    JoinDeadline = FPlatformTime::Seconds()+90.;
    FString BoundPort;
    if (!Driver->LowLevelGetNetworkNumber().Split(TEXT(":"), nullptr, &BoundPort,
        ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !BoundPort.IsNumeric() ||
        !FFileHelper::SaveStringToFile(TEXT("READY|") + BoundPort, *ReadyPath))
        FPlatformMisc::RequestExit(false);
    InitializeSpawnPreload();
}

void AMatchedRaidGameMode::InitializeSpawnPreload()
{
    // 三个固定出生中心；每个中心的 3×3 由统一的网格表计算，不再手写第二套坐标。
    SpawnCenters = {FName(TEXT("L_地表_A01")), FName(TEXT("L_地表_A04")), FName(TEXT("L_地表_D01"))};
    SpawnCenters.SetNum(FMath::Clamp(RaidPlayerCount, 1, 3));
    SeatSpawnCells.SetNum(SpawnCenters.Num());
    RequiredSpawnCells.Reset();
    for (int32 Seat = 0; Seat < SpawnCenters.Num(); ++Seat)
    {
        SeatSpawnCells[Seat] = RuinsGridMap::AreaCells(SpawnCenters[Seat], SpawnPreloadRadius);
        for (const FName& Cell : SeatSpawnCells[Seat]) RequiredSpawnCells.Add(Cell);
        UE_LOG(LogTemp, Display, TEXT("RaidSpawn 预加载 席位=%d 中心=%s 网格数=%d"),
            Seat + 1, *SpawnCenters[Seat].ToString(), SeatSpawnCells[Seat].Num());
    }
    // 只提交流送请求，让关卡流送按自己的预算异步加载，不阻塞 GameThread。
    RequestSpawnLevels();
}

void AMatchedRaidGameMode::RequestSpawnLevels()
{
    auto Request = [this](FName Name)
    {
        if (ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, Name))
        {
            Stream->SetShouldBeLoaded(true);
            Stream->SetShouldBeVisible(true);
        }
    };
    Request(FName(TEXT("L_地表")));
    for (const FName& Cell : RequiredSpawnCells) Request(Cell);
}

bool AMatchedRaidGameMode::AreServerSpawnLevelsReady(int32 Seat) const
{
    auto Ready = [this](FName Name)
    {
        const ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, Name);
        return Stream && Stream->IsLevelVisible() && Stream->GetLoadedLevel();
    };
    if (!SeatSpawnCells.IsValidIndex(Seat) || !Ready(FName(TEXT("L_地表")))) return false;
    for (const FName& Cell : SeatSpawnCells[Seat])
        if (!Ready(Cell)) return false;
    return true;
}

bool AMatchedRaidGameMode::AreClientSpawnLevelsReady(const UNetConnection* Connection, int32 Seat) const
{
    if (!Connection || !SeatSpawnCells.IsValidIndex(Seat)) return false;
    auto Ready = [this, Connection](FName Name)
    {
        const ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, Name);
        return Stream && Stream->GetLoadedLevel() &&
            Connection->ClientHasInitializedLevel(Stream->GetLoadedLevel());
    };
    if (!Ready(FName(TEXT("L_地表")))) return false;
    for (const FName& Cell : SeatSpawnCells[Seat])
        if (!Ready(Cell)) return false;
    return true;
}

void AMatchedRaidGameMode::ReportSpawnStage(APlayerController* Controller, int32 Seat, FName Stage)
{
    auto* RaidController = Cast<AMatchedRaidPlayerController>(Controller);
    if (!RaidController || RaidController->LastSpawnStage == Stage) return;
    RaidController->LastSpawnStage = Stage;
    UE_LOG(LogTemp, Display, TEXT("RaidSpawn 席位=%d 阶段=%s"), Seat + 1, *Stage.ToString());
    if (Stage == TEXT("MissingPlayerStart")) LogSpawnDiagnostics(Seat + 1);
}

void AMatchedRaidGameMode::LogSpawnDiagnostics(int32 SeatNumber)
{
    ULevelStreaming* Surface = UGameplayStatics::GetStreamingLevel(this, TEXT("L_地表"));
    UE_LOG(LogTemp, Error, TEXT("RaidSpawn 席位=%d 缺少 PlayerStart；L_地表 loaded=%d visible=%d"),
        SeatNumber, Surface && Surface->IsLevelLoaded(), Surface && Surface->IsLevelVisible());
    for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
    {
        const FVector Location = It->GetActorLocation();
        const FString LevelName = It->GetLevel() && It->GetLevel()->GetOuter()
            ? It->GetLevel()->GetOuter()->GetName() : TEXT("Unknown");
        FCollisionQueryParams Params(SCENE_QUERY_STAT(RaidSpawnDiag), true);
        FHitResult Hit;
        const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, Location,
            Location - FVector(0, 0, 500.f), ECC_Pawn, Params) && Hit.ImpactNormal.Z >= .7f;
        UE_LOG(LogTemp, Error,
            TEXT("  PlayerStart=%s Tag=%s Level=%s Visible=%d Location=(%.1f,%.1f,%.1f) Ground=%d"),
            *It->GetName(), *It->PlayerStartTag.ToString(), *LevelName,
            It->GetLevel() && It->GetLevel()->bIsVisible ? 1 : 0,
            Location.X, Location.Y, Location.Z, bGround ? 1 : 0);
    }
}

bool AMatchedRaidGameMode::IsSeatReadyToSpawn(APlayerController* Controller, int32 Seat,
    APlayerStart*& OutStart, FName& OutStage)
{
    OutStart = nullptr;
    OutStage = NAME_None;
    if (!Controller || !SeatSpawnCells.IsValidIndex(Seat))
    {
        OutStage = TEXT("InvalidSeat");
        return false;
    }
    RequestSpawnLevels();
    if (!AreServerSpawnLevelsReady(Seat)) { OutStage = TEXT("WaitingForServerGrids"); return false; }
    // 监听服主机的本地控制器没有 NetConnection，它和服务器共用同一份已加载关卡。
    if (!Controller->IsLocalController() &&
        !AreClientSpawnLevelsReady(Controller->GetNetConnection(), Seat))
    {
        OutStage = TEXT("WaitingForClientGrids");
        return false;
    }

    const FName Tag(*FString::Printf(TEXT("RaidSpawn%d"), Seat + 1));
    TArray<FString> FoundTags;
    for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
    {
        FoundTags.Add(Start->PlayerStartTag.ToString());
        if (Start->PlayerStartTag != Tag) continue;
        const UClass* PawnClass = GetDefaultPawnClassForController(Controller);
        const ACharacter* CharacterClass = PawnClass ? Cast<ACharacter>(PawnClass->GetDefaultObject()) : nullptr;
        if (!CharacterClass) { OutStage = TEXT("InvalidPawnClass"); return false; }
        const FVector Position = Start->GetActorLocation();
        const float HalfHeight = CharacterClass->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        FHitResult Ground;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(RaidSpawnGround), true);
        if (!GetWorld()->LineTraceSingleByChannel(Ground, Position,
            Position - FVector(0, 0, HalfHeight + 80.f), ECC_Pawn, Params)
            || Ground.ImpactNormal.Z < .7f)
        {
            OutStage = TEXT("WaitingForGround");
            return false;
        }
        OutStart = *Start;
        OutStage = TEXT("Ready");
        return true;
    }
    UE_LOG(LogTemp, Error, TEXT("RaidSpawn 席位=%d 缺少 %s；已找到 PlayerStart: %s"),
        Seat + 1, *Tag.ToString(), *FString::Join(FoundTags, TEXT(", ")));
    OutStage = TEXT("MissingPlayerStart");
    return false;
}

void AMatchedRaidGameMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    const FString Ticket = UGameplayStatics::ParseOption(Options,TEXT("RaidTicket"));
    const FString Reconnect = UGameplayStatics::ParseOption(Options, TEXT("RaidReconnect"));
    if (!Reconnect.IsEmpty())
    {
        if (ErrorMessage.IsEmpty() && FindReconnectSeat(Reconnect) == INDEX_NONE)
            ErrorMessage = TEXT("遗迹重连已过期或席位不可用");
        return;
    }
    if (ErrorMessage.IsEmpty() && (FPlatformTime::Seconds() >= JoinDeadline || !AvailableTickets.Contains(Ticket)))
        ErrorMessage = TEXT("遗迹入场凭证无效或已过期");
}

FString AMatchedRaidGameMode::InitNewPlayer(APlayerController* Controller, const FUniqueNetIdRepl& UniqueId,
    const FString& Options, const FString& Portal)
{
    const FString Ticket = UGameplayStatics::ParseOption(Options,TEXT("RaidTicket"));
    const FString Reconnect = UGameplayStatics::ParseOption(Options, TEXT("RaidReconnect"));
    if (!Reconnect.IsEmpty())
    {
        const int32 Seat = FindReconnectSeat(Reconnect);
        if (Seat == INDEX_NONE) return TEXT("遗迹重连已过期或席位不可用");
        const FString Error = Super::InitNewPlayer(Controller, UniqueId, Options, Portal);
        if (Error.IsEmpty()) SeatByController.Add(Controller, Seat);
        return Error;
    }
    if (FPlatformTime::Seconds() >= JoinDeadline || !AvailableTickets.Contains(Ticket))
        return TEXT("遗迹入场凭证已使用或过期");
    const FString Error = Super::InitNewPlayer(Controller, UniqueId, Options, Portal);
    if (Error.IsEmpty())
    {
        SeatByController.Add(Controller, SeatByTicket.FindChecked(Ticket));
        AvailableTickets.Remove(Ticket);
    }
    return Error;
}

void AMatchedRaidPlayerController::ClientPrepareRaidSpawn_Implementation(FName GridName, int32 PreloadRadius)
{
    PendingClientSpawnGrid = GridName;
    PendingClientSpawnRadius = FMath::Clamp(PreloadRadius, 0, 8);
}

void AMatchedRaidGameMode::SpawnReadySeats()
{
    if (!bAdmittedGroup || PendingSpawns.Num() == 0) return;
    RequestSpawnLevels();

    struct FReadySeat
    {
        APlayerController* Controller = nullptr;
        int32 Seat = INDEX_NONE;
        APlayerStart* Start = nullptr;
    };
    TArray<FReadySeat> Ready;
    bool bAllReady = true;

    for (auto It = PendingSpawns.CreateIterator(); It; ++It)
    {
        APlayerController* Controller = It->Get();
        const int32* Seat = Controller ? SeatByController.Find(Controller) : nullptr;
        if (!Controller || !Seat || !SeatSpawnCells.IsValidIndex(*Seat))
        {
            It.RemoveCurrent();
            continue;
        }
        if (Controller->GetPawn())
        {
            It.RemoveCurrent();
            continue;
        }

        auto* RaidController = CastChecked<AMatchedRaidPlayerController>(Controller);
        if (RaidController->LastSpawnStage.IsNone())
            RaidController->ClientPrepareRaidSpawn(SpawnCenters[*Seat], SpawnPreloadRadius);

        APlayerStart* Start = nullptr;
        FName Stage;
        if (!IsSeatReadyToSpawn(Controller, *Seat, Start, Stage))
        {
            // 不走“首个失败即返回”：继续检查并记录其他席位，确保预加载请求和诊断信息完整。
            ReportSpawnStage(Controller, *Seat, Stage);
            bAllReady = false;
            continue;
        }
        Ready.Add({Controller, *Seat, Start});
    }

    if (!bAllReady || Ready.Num() == 0) return;
    for (const FReadySeat& Entry : Ready)
    {
        RestartPlayerAtPlayerStart(Entry.Controller, Entry.Start);
        if (!Entry.Controller->GetPawn())
        {
            ReportSpawnStage(Entry.Controller, Entry.Seat, TEXT("SpawnFailed"));
            // 保留 PendingSpawns，下一次 Tick 继续等待并重试。
            return;
        }
        PendingSpawns.Remove(Entry.Controller);
        ReportSpawnStage(Entry.Controller, Entry.Seat, TEXT("Spawned"));
    }
}

void AMatchedRaidGameMode::Tick(float DeltaSeconds)
{
    const double Now = FPlatformTime::Seconds();

    if (!bAdmittedGroup)
    {
        bAdmittedGroup = AvailableTickets.IsEmpty() && GetNumPlayers() == RaidPlayerCount;
        if (!bAdmittedGroup)
        {
            if (JoinDeadline > 0. && Now >= JoinDeadline) FPlatformMisc::RequestExit(false);
            return;
        }
        // 三名玩家入场后开始计算地图准备超时，与网络入场超时区分。
        SpawnPrepDeadline = Now + FMath::Max(10.f, SpawnPrepTimeout);
    }

    if (Result == EExtractionResult::Waiting)
    {
        if (SpawnPrepDeadline <= 0.) SpawnPrepDeadline = Now + FMath::Max(10.f, SpawnPrepTimeout);
        // 网络入场超时（JoinDeadline）与出生区域准备超时分开处理。
        if (Now >= SpawnPrepDeadline)
        {
            UE_LOG(LogTemp, Error, TEXT("遗迹出生区域准备超时：席位或客户端网格未在 %.0f 秒内就绪"),
                SpawnPrepTimeout);
            FPlatformMisc::RequestExit(false);
            return;
        }
        SpawnReadySeats();
    }

    if (Result != EExtractionResult::Waiting && !IsRunning())
    {
        if (EmptyDeadline > 0. && Now >= EmptyDeadline) FPlatformMisc::RequestExit(false);
        return;
    }

    if (Result == EExtractionResult::Waiting)
    {
        TArray<ARuinsMapCharacter*> Players;
        for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
            if (auto* PC = It->Get())
                if (auto* Pawn = Cast<ARuinsMapCharacter>(PC->GetPawn())) Players.Add(Pawn);
        if (Players.Num() != RaidPlayerCount) return;

        // 联机房间暂用独立的局内装备，避免三人读写同一个营地档案。
        auto* Definitions = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        if (!Definitions)
        {
            FPlatformMisc::RequestExit(false);
            return;
        }
        TArray<FRaidCampSnapshot> Loadouts;
        Loadouts.SetNum(RaidPlayerCount);
        for (int32 Seat = 0; Seat < AccountsBySeat.Num(); ++Seat)
        {
            if (!AccountsBySeat[Seat].IsValid()) continue;
            FString Json;
            if (!FFileHelper::LoadFileToString(Json, *(ReadyFile + FString::Printf(TEXT(".loadout%d"), Seat))) ||
                !FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Loadouts[Seat], 0, 0))
            {
                FPlatformMisc::RequestExit(false);
                return;
            }
        }
        if (FPaths::FileExists(ReadyFile + TEXT(".retired")))
        {
            FPlatformMisc::RequestExit(false);
            return;
        }

        // 三名玩家统一进入 Playing；请求会话只在这里初始化一次。
        Remaining = FMath::Max(1.f, RoundDuration);
        MatchRequestSessionId = NextRequestSessionId++;
        bool bInitialized = true;
        for (int32 Seat = 0; Seat < Players.Num(); ++Seat)
        {
            auto* Pawn = Players[Seat];
            auto* Bag = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
            if (!Bag)
            {
                bInitialized = false;
                break;
            }
            FParticipant& Participant = Participants.AddDefaulted_GetRef();
            Participant.Pawn = Pawn;
            Participant.Seat = SeatByController.FindChecked(CastChecked<APlayerController>(Pawn->GetController()));
            Bag->ItemTable = Definitions;
            if (AccountsBySeat[Participant.Seat].IsValid())
            {
                Bag->LoadContents(Loadouts[Participant.Seat].Pack);
                UE_LOG(LogTemp, Display, TEXT("遗迹服务器已装载席位 %d 配装，共 %d 摞"),
                    Participant.Seat, Bag->Contents().Num());
            }
            else
            {
                Bag->AddItemToSlot(Participant.Seat == 0 ? TEXT("ScoutBow") : TEXT("SurveyBlade"), 0);
                if (Participant.Seat == 0) Bag->AddItemToGrid(TEXT("StoneBolt"), 0, 0, 12);
            }
            Pawn->BeginRaidRequestSession(MatchRequestSessionId);
            Pawn->SetNetworkRaidPlayerCount(RaidPlayerCount);
            Pawn->InitializeRaidSafe(Loadouts[Participant.Seat].Safe, Definitions);
            Pawn->ApplyTraining(Loadouts[Participant.Seat].Milestones);
            if (!Pawn->GetRaidSafe())
            {
                bInitialized = false;
                break;
            }
            if (InitialItemQuantities.Num() < Players.Num()) InitialItemQuantities.SetNum(Players.Num());
            InitialItemQuantities[Participant.Seat].Reset();
            for (const FInventoryItem& Item : Loadouts[Participant.Seat].Pack)
                InitialItemQuantities[Participant.Seat].FindOrAdd(Item.ItemID) += Item.StackCount;
            for (const FInventoryItem& Item : Loadouts[Participant.Seat].Safe)
                InitialItemQuantities[Participant.Seat].FindOrAdd(Item.ItemID) += Item.StackCount;
        }
        if (!bInitialized)
        {
            UE_LOG(LogTemp, Error, TEXT("遗迹出生装备初始化失败"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        // 三个 Pawn、配装、保险箱全部初始化成功后才提交正式开局标记；
        // 标记失败不得进入 Playing，开局前失败仍可走 RefundPack。
        if (!FFileHelper::SaveStringToFile(TEXT("STARTED"), *(ReadyFile + TEXT(".started"))))
        {
            UE_LOG(LogTemp, Error, TEXT("遗迹开局标记保存失败，退出并保留配装锁"));
            FPlatformMisc::RequestExit(false);
            return;
        }

        Result = EExtractionResult::Playing;
        for (FParticipant& Participant : Participants)
            if (auto* Pawn = Participant.Pawn.Get())
                Pawn->SetNetworkRaidStatus(Remaining, 0.f, false, uint8(Participant.Outcome));
    }
    if (IsRunning()) Super::Tick(DeltaSeconds);
}

bool AMatchedRaidGameMode::IsActiveRaidPlayer(const ACombatCharacter* Player) const
{
    return IsRunning() && IsValid(Player) && Player->Health > 0.f &&
        Participants.ContainsByPredicate([Player](const FParticipant& Participant)
        {
            return Participant.Pawn.Get() == Player && Participant.Outcome == EExtractionResult::Playing
                && Participant.PendingOutcome == EExtractionResult::Waiting;
        });
}

ACombatCharacter* AMatchedRaidGameMode::GetRunPlayer() const
{
    for (const auto& Participant : Participants)
        if (IsActiveRaidPlayer(Participant.Pawn.Get())) return Participant.Pawn.Get();
    return nullptr;
}

ACombatCharacter* AMatchedRaidGameMode::FindRaidTarget(FVector Origin) const
{
    ACombatCharacter* Nearest = nullptr;
    double BestDistance = TNumericLimits<double>::Max();
    for (const auto& Participant : Participants)
    {
        auto* Pawn = Participant.Pawn.Get();
        if (!IsActiveRaidPlayer(Pawn)) continue;
        const double Distance = FVector::DistSquared(Origin, Pawn->GetActorLocation());
        if (Distance >= BestDistance) continue;
        BestDistance = Distance;
        Nearest = Pawn;
    }
    return Nearest;
}

void AMatchedRaidGameMode::AdvanceRun(float DeltaSeconds)
{
    if (!IsRunning() || DeltaSeconds <= 0.f) return;
    Elapsed += DeltaSeconds;
    Remaining = FMath::Max(0.f, FMath::Max(1.f, RoundDuration) - Elapsed);
    bExitOpen = Elapsed >= FMath::Max(0.f, ExitOpenTime);
    const float OpenDelta = FMath::Min(DeltaSeconds, FMath::Max(0.f, Elapsed-ExitOpenTime));
    TArray<AExtractionZone*> Exits;
    if (bExitOpen)
        for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
            if (!It->IsA<AExtractionFogZone>()) Exits.Add(*It);

    bool bAnyonePlaying = false;
    for (FParticipant& Participant : Participants)
    {
        if (Participant.Outcome != EExtractionResult::Playing) continue;
        if (Participant.PendingOutcome != EExtractionResult::Waiting)
        {
            FinishParticipant(Participant, Participant.PendingOutcome);
            bAnyonePlaying |= Participant.Outcome == EExtractionResult::Playing;
            continue;
        }
        auto* Pawn = Participant.Pawn.Get();
        if (!Pawn || Pawn->Health <= 0.f)
        {
            FinishParticipant(Participant, EExtractionResult::Dead);
            bAnyonePlaying |= Participant.Outcome == EExtractionResult::Playing;
            continue;
        }
        if (Remaining <= 0.f)
        {
            FinishParticipant(Participant, EExtractionResult::TimedOut);
            bAnyonePlaying |= Participant.Outcome == EExtractionResult::Playing;
            continue;
        }
        if (Participant.ReconnectDeadline > 0.)
        {
            if (FPlatformTime::Seconds() >= Participant.ReconnectDeadline)
                FinishParticipant(Participant, EExtractionResult::TimedOut);
            bAnyonePlaying |= Participant.Outcome == EExtractionResult::Playing;
            continue;
        }
        const bool bInside = Exits.ContainsByPredicate([Pawn](const auto* Exit){return Exit->ContainsPlayer(Pawn);});
        Participant.ExitProgress = bInside ? Participant.ExitProgress + OpenDelta : 0.f;
        if (bInside && Participant.ExitProgress >= FMath::Max(.1f, ExtractionDuration))
        {
            FinishParticipant(Participant, EExtractionResult::Extracted);
            bAnyonePlaying |= Participant.Outcome == EExtractionResult::Playing;
        }
        else
        {
            bAnyonePlaying = true;
            Pawn->SetNetworkRaidStatus(FMath::CeilToFloat(Remaining),
                Participant.ExitProgress / FMath::Max(.1f, ExtractionDuration), bExitOpen, uint8(Participant.Outcome));
        }
    }
    if (!bAnyonePlaying)
    {
        Result = EExtractionResult::TimedOut;
        EmptyDeadline = FPlatformTime::Seconds() + 12.;
    }
}

void AMatchedRaidGameMode::FinishParticipant(FParticipant& Participant, EExtractionResult Outcome)
{
    if (Participant.Outcome != EExtractionResult::Playing) return;
    if (RaidId.IsValid() && Participant.Seat != INDEX_NONE)
    {
        if (!Participant.Receipt.IsValid())
        {
            Participant.PendingOutcome = Outcome;
            Participant.Receipt.Reset(NewObject<URaidExtractionReceipt>());
            Participant.Receipt->RaidId = RaidId;
            Participant.Receipt->Seat = Participant.Seat;
            if (AccountsBySeat.IsValidIndex(Participant.Seat))
                Participant.Receipt->AccountId = AccountsBySeat[Participant.Seat];
            Participant.Receipt->Outcome = uint8(Outcome);
            if (TicketsBySeat.IsValidIndex(Participant.Seat))
                Participant.Receipt->ClaimTicket = TicketsBySeat[Participant.Seat];
            if (auto* Pawn = Participant.Pawn.Get())
            {
                const TArray<FInventoryItem> FinalPack = Pawn->InventoryComponent->Contents();
                Participant.Receipt->Kills=Pawn->RaidKills;
                Participant.Receipt->FinalPack = FinalPack;
                if (auto* Safe = Pawn->GetRaidSafe()) Participant.Receipt->FinalSafe = Safe->Contents();
                Participant.Receipt->bHasFinalSnapshot = true;
                if (Outcome == EExtractionResult::Extracted)
                {
                    TMap<FName, int32> FinalQuantities;
                    for (const FInventoryItem& Item : FinalPack)
                        FinalQuantities.FindOrAdd(Item.ItemID) += Item.StackCount;
                    for (const FInventoryItem& Item : Participant.Receipt->FinalSafe)
                        FinalQuantities.FindOrAdd(Item.ItemID) += Item.StackCount;
                    const TMap<FName, int32> Initial = InitialItemQuantities.IsValidIndex(Participant.Seat)
                        ? InitialItemQuantities[Participant.Seat] : TMap<FName, int32>();
                    Participant.Receipt->ExtractedItems = ComputeRaidLootDelta(Initial, FinalQuantities);
                }
                Pawn->SetNetworkRaidStatus(Remaining, 1.f, bExitOpen, uint8(EExtractionResult::Settling));
                Pawn->GetCharacterMovement()->StopMovementImmediately();
                Pawn->GetCharacterMovement()->DisableMovement();
                Pawn->SetActorEnableCollision(false);
            }
        }
        Outcome = Participant.PendingOutcome;
        const double Now = FPlatformTime::Seconds();
        if (Now < Participant.NextReceiptAttempt) return;
        if (!Participant.Receipt->SaveOnce())
        {
            Participant.NextReceiptAttempt = Now + 2.;
            UE_LOG(LogTemp, Error, TEXT("撤离凭据保存失败，等待重试，对局 %s 席位 %d"),
                *RaidId.ToString(), Participant.Seat);
            return;
        }
    }
    Participant.Outcome = Outcome;
    if (auto* Pawn = Participant.Pawn.Get())
    {
        // 结算落盘后才释放战利品，保险箱不参与死亡掉落。
        if(Outcome==EExtractionResult::Dead && Participant.Receipt.IsValid()){
            int32 Index=0;
            for(auto I:Participant.Receipt->FinalPack){
                auto* Def=Pawn->InventoryComponent->GetDefinition(I.ItemID);
                if(!Def || !Def->AllowDrop || I.IsEmpty())continue;
                const float Angle=Index++*2.4f;
                FVector Start=Pawn->GetActorLocation()+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*FMath::Min(100.f,12.f*Index);
                FHitResult Floor;
                FCollisionQueryParams Params(SCENE_QUERY_STAT(RaidDeathLoot),false,Pawn);
                if(GetWorld()->LineTraceTestByChannel(Pawn->GetActorLocation(),Start,ECC_Visibility,Params))Start=Pawn->GetActorLocation();
                if(!GetWorld()->LineTraceSingleByChannel(Floor,Start,Start-FVector(0,0,300),ECC_WorldStatic,Params))continue;
                FTransform T(Floor.ImpactPoint+FVector(0,0,8));
                auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
                if(!Ground)continue;
                I.Container=EContainerType::Grid;I.SlotIndex=INDEX_NONE;I.GridX=I.GridY=0;
                Ground->PointID=FGuid::NewGuid().ToString();
                auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(Ground->PointID);
                Record.Items={I};Record.Searched=true;Ground->FinishSpawning(T);
            }
        }
        if (Outcome != EExtractionResult::Extracted)
            Pawn->InventoryComponent->ClearInventory();
        Pawn->SetNetworkRaidStatus(Remaining, 0.f, bExitOpen, uint8(Outcome));
        Pawn->GetCharacterMovement()->StopMovementImmediately();
        Pawn->GetCharacterMovement()->DisableMovement();
        Pawn->SetActorEnableCollision(false);
        Pawn->SetActorHiddenInGame(true);
        Pawn->ForceNetUpdate();
    }
}

void AMatchedRaidGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
    if (!DeadController) return;
    for (FParticipant& Participant : Participants)
        if (Participant.Pawn.Get() == DeadController->GetPawn())
            FinishParticipant(Participant, EExtractionResult::Dead);
}

void AMatchedRaidGameMode::Logout(AController* Exiting)
{
    if (auto* Controller = Cast<APlayerController>(Exiting))
    {
        RetainDisconnectedPawn(Controller);
        PendingSpawns.Remove(Controller);
        SeatByController.Remove(Controller);
    }
    Super::Logout(Exiting);
}
