#include "Game/RaidAccountSave.h"
#include "Gameplay/RaidDesign.h"
#include "Game/RaidExtractionReceipt.h"
#include "Game/RuinsMapGameMode.h"
#include "Engine/GameInstance.h"
#include "Inventory/InventoryComponent.h"
#include "Quests/RuinsQuests.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

static FString AccountPath(const FGuid& Credential)
{
    const FString Token = Credential.ToString(EGuidFormats::Digits);
    FTCHARToUTF8 Bytes(*Token);
    uint8 Hash[FSHA1::DigestSize];
    FSHA1::HashBuffer(Bytes.Get(), Bytes.Length(), Hash);
    return FPaths::ProjectSavedDir() / TEXT("RaidAccounts") / (BytesToHex(Hash, sizeof Hash) + TEXT(".sav"));
}

URaidAccountSave* URaidAccountSave::Create(FGuid& Credential)
{
    Credential = FGuid::NewGuid();
    auto* Profile = NewObject<URaidAccountSave>();
    Profile->AccountId = FGuid::NewGuid();
    return Profile->Save(Credential, false) ? Profile : nullptr;
}

URaidAccountSave* URaidAccountSave::Load(const FGuid& Credential)
{
    if (!Credential.IsValid()) return nullptr;
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *AccountPath(Credential), FILEREAD_Silent)) return nullptr;
    auto* Profile = Cast<URaidAccountSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    return Profile && Profile->AccountId.IsValid() ? Profile : nullptr;
}

bool URaidAccountSave::ApplyResult(const FGuid& Credential, const URaidExtractionReceipt& Receipt)
{
    if (Receipt.AccountId != AccountId || !AccountId.IsValid() || !Receipt.RaidId.IsValid() ||
        Receipt.Seat < 0 || Receipt.Seat >= 3) return false;
    const FString Key = FString::Printf(TEXT("%s:%d"), *Receipt.RaidId.ToString(EGuidFormats::Digits), Receipt.Seat);
    if (AppliedResults.Contains(Key)) return true;
    // 历史结算不得覆盖当前对局的携带状态；配装锁必须与结算的 Raid/Seat/Ticket 完全对应。
    if (LockedRaid.IsValid())
    {
        if (LockedRaid != Receipt.RaidId) return false;
        if (LockedSeat != INDEX_NONE && LockedSeat != Receipt.Seat) return false;
        if (!LockedTicket.IsEmpty() && LockedTicket != Receipt.ClaimTicket) return false;
    }
    if (Receipt.bHasFinalSnapshot && LockedRaid != Receipt.RaidId) return false;

    auto* Next = DuplicateObject(this, GetTransientPackage());
    if (Receipt.bHasFinalSnapshot)
    {
        for (const FInventoryItem& Item : Receipt.FinalPack)
            if (Item.ItemID.IsNone() || Item.StackCount <= 0) return false;
        for (const FInventoryItem& Item : Receipt.FinalSafe)
            if (Item.ItemID.IsNone() || Item.StackCount <= 0) return false;
        auto* Camp = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(Next->CampData));
        if (!Camp) return false;
        Camp->PackItems = Receipt.Outcome == uint8(EExtractionResult::Extracted)
            ? Receipt.FinalPack : TArray<FInventoryItem>();
        Camp->SafeItems = Receipt.FinalSafe;
        if(Receipt.Outcome==uint8(EExtractionResult::Extracted))URaidDesign::Award(Camp->Milestones,"Escape");
        if(!Camp->Active.IsNone()){
            auto* List=LoadObject<URuinsQuestList>(nullptr,TEXT("/Game/任务/DA_遗迹任务列表.DA_遗迹任务列表"));
            if(auto* Q=List?List->Find(Camp->Active):nullptr;Q && Q->Goal==EQuestGoal::Kill)
                Camp->Progress=FMath::Min(Q->Count,Camp->Progress+Receipt.Kills.FindRef(FName(*Q->Enemy.GetAssetName())));
        }
        for(auto& Pair:Receipt.Kills)URaidDesign::Award(Camp->Milestones,FName(*(TEXT("Kill.")+Pair.Key.ToString())),Pair.Value);
        if (!UGameplayStatics::SaveGameToMemory(Camp, Next->CampData)) return false;
        for (const FInventoryItem& Item : Receipt.ExtractedItems)
        {
            if (Item.ItemID.IsNone() || Item.StackCount <= 0) return false;
            int32& Count = Next->RaidMaterials.FindOrAdd(Item.ItemID);
            if (Count > MAX_int32 - Item.StackCount) return false;
            Count += Item.StackCount;
        }
    }
    else if (Receipt.Outcome == uint8(EExtractionResult::Extracted))
    {
        // 旧凭据兼容：仍按旧版 PendingWarehouseLoot 路径处理，不直接丢弃。
        for (const FInventoryItem& Item : Receipt.ExtractedItems)
        {
            if (Item.ItemID.IsNone() || Item.StackCount <= 0) return false;
            int32& Count = Next->RaidMaterials.FindOrAdd(Item.ItemID);
            if (Count > MAX_int32 - Item.StackCount) return false;
            Count += Item.StackCount;
            Next->PendingWarehouseLoot.Add(Item);
        }
    }
    if (Next->LockedRaid == Receipt.RaidId)
    {
        if (LockedSeat != INDEX_NONE && Receipt.Seat != LockedSeat) return false;
        if (Receipt.Outcome == uint8(EExtractionResult::Waiting)) return RefundPack(Credential, Receipt.RaidId);
        Next->ClearPackLock();
        ++Next->CampRevision;
    }
    Next->AppliedResults.Add(Key);
    if (!Next->Save(Credential, true)) return false;
    RaidMaterials = MoveTemp(Next->RaidMaterials);
    PendingWarehouseLoot = MoveTemp(Next->PendingWarehouseLoot);
    AppliedResults = MoveTemp(Next->AppliedResults);
    CampData = MoveTemp(Next->CampData);
    CampRevision = Next->CampRevision;
    bRecoveryPending = false;
    RecoveryIssue.Reset();
    if (!Next->LockedRaid.IsValid()) ClearPackLock();
    return true;
}

void URaidAccountSave::ClearPackLock()
{
    LockedRaid.Invalidate();
    LockedSeat = INDEX_NONE;
    LockedTicket.Reset();
    LockedAtUtc = FDateTime();
    LockedPack.Reset();
    LockedSafe.Reset();
    bHasLockedSafe = false;
    bRecoveryPending = false;
    RecoveryIssue.Reset();
}

bool URaidAccountSave::RecoverPack(const FGuid& Credential, bool bRoomManaged, bool bRoomExited)
{
    if (!LockedRaid.IsValid()) return true;

    for (int32 Seat = 0; Seat < 3; ++Seat)
    {
        if (LockedSeat != INDEX_NONE && LockedSeat != Seat) continue;
        const auto* Receipt = URaidExtractionReceipt::Load(LockedRaid, Seat);
        if (Receipt && Receipt->AccountId == AccountId &&
            (LockedTicket.IsEmpty() || Receipt->ClaimTicket == LockedTicket))
            return ApplyResult(Credential, *Receipt);
    }

    // 旧版本没有保存席位和启动时间。缺失结算记录时保留锁定，避免把已消耗的配装退回。
    if (LockedSeat < 0 || LockedSeat >= 3 || LockedTicket.IsEmpty()) return true;
    const FString Ready = FPaths::ProjectSavedDir() / TEXT("MatchRooms") /
        (LockedRaid.ToString(EGuidFormats::Digits) + TEXT(".ready"));

    if (!bRoomExited)
    {
        if (bRoomManaged) return true;
        const auto ReadOwnerPid = [&Ready]()
        {
            FString Text;
            uint32 Pid = 0;
            return FFileHelper::LoadFileToString(Text, *(Ready + TEXT(".owner")), FFileHelper::EHashOptions::None, FILEREAD_Silent) &&
                Text.IsNumeric() && LexTryParseString(Pid, *Text) ? Pid : 0;
        };
        const uint32 Owner = ReadOwnerPid();
        if (Owner && FPlatformProcess::IsApplicationRunning(Owner)) return true;
        // 大厅可能在写完配装、子服写出进程号前崩溃，先给启动中的子服留出时间。
        if (!Owner && (FDateTime::UtcNow() - LockedAtUtc).GetTotalSeconds() < 120.) return true;
        const FString Retired = Ready + TEXT(".retired");
        if (!FPaths::FileExists(Retired) && !FFileHelper::SaveStringToFile(TEXT("RETIRED"), *Retired)) return false;
        const uint32 LateOwner = ReadOwnerPid();
        if (LateOwner && FPlatformProcess::IsApplicationRunning(LateOwner)) return true;
    }

    auto* Receipt = NewObject<URaidExtractionReceipt>();
    Receipt->RaidId = LockedRaid;
    Receipt->AccountId = AccountId;
    Receipt->Seat = LockedSeat;
    Receipt->ClaimTicket = LockedTicket;
    const bool bStarted = FPaths::FileExists(Ready + TEXT(".started"));
    if (bStarted)
    {
        // 已开局且没有结算凭据：保险箱可能已被移出/被他人拾取并撤离，
        // 恢复 LockedSafe 会产生复制。这里保留锁定并标记待人工处理，不自动改资产。
        if (!bRecoveryPending)
        {
            auto* Next = DuplicateObject(this, GetTransientPackage());
            Next->bRecoveryPending = true;
            Next->RecoveryIssue = TEXT("开局后子服异常退出且无结算凭据；资产状态不确定，保留锁定等待人工恢复");
            if (!Next->Save(Credential, true)) return false;
            bRecoveryPending = true;
            RecoveryIssue = Next->RecoveryIssue;
        }
        UE_LOG(LogTemp, Warning, TEXT("Raid 结算阻塞：%s（Raid=%s Seat=%d）"),
            *RecoveryIssue, *LockedRaid.ToString(EGuidFormats::Digits), LockedSeat);
        return true;
    }
    Receipt->Outcome = uint8(EExtractionResult::Waiting);
    return Receipt->SaveOnce() && ApplyResult(Credential, *Receipt);
}

bool URaidAccountSave::LockPack(const FGuid& Credential, UGameInstance* Instance, const FGuid& Raid,
    int32 Seat, const FString& Ticket, FRaidCampSnapshot& Snapshot)
{
    if (!Raid.IsValid() || LockedRaid.IsValid() || Seat < 0 || Seat >= 3 || Ticket.IsEmpty()) return false;
    const TArray<FString> View = {TEXT("view")};
    if (!RunCampCommand(Credential, Instance, View, Snapshot)) return false;
    auto* Profile = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(CampData));
    if (!Profile) return false;

    auto* Next = DuplicateObject(this, GetTransientPackage());
    if(auto* Table=GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous())
        for(auto* Bag:{&Snapshot.Pack,&Snapshot.Safe})for(auto& I:*Bag)
            if(auto* Def=Table->FindRow<FItemDefinition>(I.ItemID,TEXT("出战"),false);Def && !Def->AllowRaid)return false;
    Next->LockedRaid = Raid;
    Next->LockedSeat = Seat;
    Next->LockedTicket = Ticket;
    Next->LockedAtUtc = FDateTime::UtcNow();
    Next->LockedPack = Snapshot.Pack;
    Next->LockedSafe = Snapshot.Safe;
    Next->bHasLockedSafe = true;
    Next->bRecoveryPending = false;
    Next->RecoveryIssue.Reset();
    ++Next->CampRevision;
    Profile->PackItems.Reset();
    Profile->SafeItems.Reset();
    if (!UGameplayStatics::SaveGameToMemory(Profile, Next->CampData) || !Next->Save(Credential, true)) return false;
    CampData = MoveTemp(Next->CampData);
    CampRevision = Next->CampRevision;
    LockedRaid = Raid;
    LockedSeat = Seat;
    LockedTicket = Ticket;
    LockedAtUtc = Next->LockedAtUtc;
    LockedPack = Snapshot.Pack;
    LockedSafe = Snapshot.Safe;
    bHasLockedSafe = true;
    return true;
}

bool URaidAccountSave::RefundPack(const FGuid& Credential, const FGuid& Raid)
{
    if (LockedRaid != Raid) return true;
    auto* Profile = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(CampData));
    if (!Profile || !Profile->PackItems.IsEmpty()) return false;

    auto* Next = DuplicateObject(this, GetTransientPackage());
    Profile->PackItems = LockedPack;
    if (bHasLockedSafe) Profile->SafeItems = LockedSafe;
    Next->ClearPackLock();
    ++Next->CampRevision;
    if (!UGameplayStatics::SaveGameToMemory(Profile, Next->CampData) || !Next->Save(Credential, true)) return false;
    CampData = MoveTemp(Next->CampData);
    CampRevision = Next->CampRevision;
    ClearPackLock();
    return true;
}

static void BuildCampItemDelta(const TArray<FInventoryItem>& Before, TArray<FInventoryItem>& After,
    TArray<int32>& Removed)
{
    TMap<int32, const FInventoryItem*> OldByUid;
    OldByUid.Reserve(Before.Num());
    for (const auto& Item : Before) OldByUid.Add(Item.UID, &Item);
    After.RemoveAll([&OldByUid](const FInventoryItem& Item)
    {
        const FInventoryItem* Old = OldByUid.FindRef(Item.UID);
        OldByUid.Remove(Item.UID);
        return Old && Old->ItemID == Item.ItemID && Old->Container == Item.Container &&
            Old->GridX == Item.GridX && Old->GridY == Item.GridY && Old->SlotIndex == Item.SlotIndex &&
            Old->Energy==Item.Energy && Old->InstanceId==Item.InstanceId && Old->Durability==Item.Durability && Old->StackCount == Item.StackCount && Old->bRotated == Item.bRotated;
    });
    OldByUid.GenerateKeyArray(Removed);
}

bool URaidAccountSave::RunCampCommand(const FGuid& Credential, UGameInstance* Instance,
    TConstArrayView<FString> Command, FRaidCampSnapshot& Snapshot)
{
    if (!Instance || Command.IsEmpty()) return false;
    auto* Camp = NewObject<URuinsQuests>(Instance);
    Camp->bServerCampTransaction = true;
    Camp->List = LoadObject<URuinsQuestList>(nullptr, TEXT("/Game/任务/DA_遗迹任务列表.DA_遗迹任务列表"));
    Camp->State = CampData.IsEmpty() ? NewObject<URuinsQuestSave>(Camp) :
        Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(CampData));
    if (!Camp->State) return false;
    const int32 PriorVersion=Camp->State->GridVersion;
    Camp->InitStorage();

    const FString& Operation = Command[0];
    int32 ClientRevision = INDEX_NONE;
    const bool bSendDelta = Command.IsValidIndex(1) &&
        LexTryParseString(ClientRevision, *Command[1]) && ClientRevision == CampRevision;
    const TArray<FInventoryItem> PreviousWarehouse = bSendDelta ? Camp->Warehouse->Contents() : TArray<FInventoryItem>();
    const TArray<FInventoryItem> PreviousPack = bSendDelta ? Camp->CampPack->Contents() : TArray<FInventoryItem>();
    const TArray<FInventoryItem> PreviousSafe = bSendDelta ? Camp->Safe->Contents() : TArray<FInventoryItem>();
    bool bCommitted = false;
    const auto Parse = [Command](int32 Index, int32& Value)
    {
        return Command.IsValidIndex(Index) && LexTryParseString(Value, *Command[Index]);
    };
    if (Operation != TEXT("view"))
    {
        int32 Revision;
        if (LockedRaid.IsValid()) Snapshot.Issue = TEXT("出战配装已锁定，请等待本局结算");
        else if (!Parse(1, Revision) || Revision != CampRevision)
            Snapshot.Issue = TEXT("营地数据已变化，请刷新后再确认");
        else if (Operation == TEXT("deposit") && Command.Num() == 2)
            bCommitted = Camp->DepositAll();
        else if (Operation == TEXT("upgrade") && Command.Num() == 3)
        {
            int32 Facility;
            if (Parse(2, Facility) && Facility >= 0 && Facility <= int32(ECampFacility::Storage))
                bCommitted = Camp->UpgradeFacility(ECampFacility(Facility));
        }
        else if (Operation == TEXT("order") && Command.Num() == 6)
        {
            FCampOrder Order;
            int32 Action;
            if (Parse(2, Action) && Action >= 0 && Action <= int32(ECampAction::Sell) &&
                Parse(3, Order.Index) && Parse(4, Order.UID) &&
                Parse(5, Order.Quantity) && Order.Quantity > 0 && Order.Quantity <= 999)
            {
                Order.Action = ECampAction(Action);
                bCommitted = Camp->ConfirmCamp(Order, Camp->QuoteCamp(Order));
            }
        }
        else if (Operation == TEXT("move") && Command.Num() == 9)
        {
            const TArray<UInventoryComponent*> Bags = {Camp->Warehouse, Camp->CampPack, Camp->Safe};
            int32 From, To, Uid, Rotated, X, Y, Slot;
            if (Parse(2, From) && Parse(3, To) && Parse(4, Uid) && Parse(5, Rotated) &&
                Parse(6, X) && Parse(7, Y) && Parse(8, Slot) && (Rotated == 0 || Rotated == 1) &&
                Bags.IsValidIndex(From) && Bags.IsValidIndex(To) && X >= 0 && Y >= 0 &&
                X < Bags[To]->GridWidth && Y < Bags[To]->GridHeight && Slot >= INDEX_NONE &&
                (Slot == INDEX_NONE || Bags[To]->Slots.IsValidIndex(Slot)))
                bCommitted = Camp->TransferItem(Bags[From], Uid, Bags[To], Rotated != 0, {X, Y}, Slot);
        }
        else if (Operation == TEXT("accept") && Command.Num() == 3 && Command[2].Len() <= 64)
            bCommitted = Camp->Accept(FName(*Command[2]));
        else if (Operation == TEXT("abandon") && Command.Num() == 2) bCommitted = Camp->Abandon();
        else if (Operation == TEXT("deliver") && Command.Num() == 2) bCommitted = Camp->Claim();

        if (!bCommitted && Snapshot.Issue.IsEmpty())
            Snapshot.Issue = Camp->Error.IsEmpty() ? TEXT("营地操作失败") : Camp->Error;
    }

    TArray<FInventoryItem> Deferred = PendingWarehouseLoot;
    if (!LockedRaid.IsValid() && !Deferred.IsEmpty() && (Operation == TEXT("view") || bCommitted))
    {
        Deferred.RemoveAll([Camp](const FInventoryItem& Item)
        {
            return Camp->Warehouse->GetDefinition(Item.ItemID) &&
                Camp->Warehouse->AddItemAuto(Item.ItemID, Item.StackCount) != INDEX_NONE;
        });
        if (Deferred.Num() != PendingWarehouseLoot.Num())
        {
            Camp->State->WarehouseItems = Camp->Warehouse->Contents();
            bCommitted = true;
        }
    }
    if (PriorVersion!=Camp->State->GridVersion || CampData.IsEmpty() || bCommitted)
    {
        auto* Next = DuplicateObject(this, GetTransientPackage());
        if (!UGameplayStatics::SaveGameToMemory(Camp->State.Get(), Next->CampData)) return false;
        Next->PendingWarehouseLoot = Deferred;
        if (bCommitted) ++Next->CampRevision;
        if (!Next->Save(Credential, true)) return false;
        CampData = MoveTemp(Next->CampData);
        PendingWarehouseLoot = MoveTemp(Next->PendingWarehouseLoot);
        CampRevision = Next->CampRevision;
    }

    const auto* Profile = Camp->State.Get();
    Snapshot.Revision = CampRevision;
    Snapshot.Milestones=Profile->Milestones;
    Snapshot.Credits = Profile->Credits;
    Snapshot.WarehouseRows = Profile->WarehouseRows;
    Snapshot.ShopLevel = Profile->ShopLevel;
    Snapshot.CraftLevel = Profile->CraftLevel;
    Snapshot.StorageLevel = Profile->StorageLevel;
    Snapshot.Warehouse = Camp->Warehouse->Contents();
    Snapshot.Pack = Camp->CampPack->Contents();
    Snapshot.Safe = Camp->Safe->Contents();
    if (bSendDelta)
    {
        Snapshot.DeltaBaseRevision = ClientRevision;
        BuildCampItemDelta(PreviousWarehouse, Snapshot.Warehouse, Snapshot.RemovedWarehouse);
        BuildCampItemDelta(PreviousPack, Snapshot.Pack, Snapshot.RemovedPack);
        BuildCampItemDelta(PreviousSafe, Snapshot.Safe, Snapshot.RemovedSafe);
    }
    Snapshot.ActiveQuest = Profile->Active;
    Snapshot.QuestProgress = Profile->Progress;
    Snapshot.CompletedQuests = Profile->Completed;
    return true;
}

bool URaidAccountSave::Save(const FGuid& Credential, bool bReplace)
{
    if (!Credential.IsValid()) return false;
    const FString Path = AccountPath(Credential);
    auto& Files = IFileManager::Get();
    if (!Files.MakeDirectory(*FPaths::GetPath(Path), true)) return false;
    const FString Temp = Path + TEXT(".pending");
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(this, Bytes) || !FFileHelper::SaveArrayToFile(Bytes, *Temp)) return false;
    // UE 文件管理器覆盖已有文件时可能先删除旧文件。用平台的同盘替换保留失败前的版本。
#if PLATFORM_WINDOWS
    return ::MoveFileExW(*Temp, *Path, MOVEFILE_WRITE_THROUGH | (bReplace ? MOVEFILE_REPLACE_EXISTING : 0)) != 0;
#else
    return Files.Move(*Path, *Temp, bReplace, false, false, true);
#endif
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidAccountSettlementTest, "Wangyi.Extraction.AccountSettlement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidAccountSettlementTest::RunTest(const FString&)
{
    FGuid Credential, OtherCredential;
    const auto* Registered = URaidAccountSave::Create(Credential);
    auto* Other = URaidAccountSave::Create(OtherCredential);
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*AccountPath(Credential));
        IFileManager::Get().Delete(*AccountPath(OtherCredential));
    };
    auto* Account = URaidAccountSave::Load(Credential);
    if (!TestNotNull(TEXT("Account survives reload"), Account) || !Registered || !Other) return false;

    auto* Receipt = NewObject<URaidExtractionReceipt>();
    Receipt->RaidId = FGuid::NewGuid();
    Receipt->AccountId = Registered->AccountId;
    Receipt->Seat = 1;
    Receipt->Outcome = uint8(EExtractionResult::Extracted);
    auto& Stack = Receipt->ExtractedItems.AddDefaulted_GetRef();
    Stack.ItemID = TEXT("RuinsShard");
    Stack.StackCount = 3;
    TestFalse(TEXT("Another account cannot redeem the receipt"), Other->ApplyResult(OtherCredential, *Receipt));
    TestTrue(TEXT("Owner receives the first settlement"), Account->ApplyResult(Credential, *Receipt));
    Account = URaidAccountSave::Load(Credential);
    if (!TestNotNull(TEXT("Settlement persists"), Account)) return false;
    TestTrue(TEXT("A replay is acknowledged"), Account->ApplyResult(Credential, *Receipt));
    TestEqual(TEXT("A replay does not credit loot again"), Account->RaidMaterials.FindRef(Stack.ItemID), 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidPackRecoveryTest, "Wangyi.Extraction.PackRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidPackRecoveryTest::RunTest(const FString&)
{
    auto& Files = IFileManager::Get();
    const FString Rooms = FPaths::ProjectSavedDir() / TEXT("MatchRooms");
    if (!Files.MakeDirectory(*Rooms, true)) return false;
    struct FRecoveryCase
    {
        FGuid Credential;
        FGuid Raid;
        FString Ready;
    };
    TArray<FRecoveryCase> Cases;
    ON_SCOPE_EXIT
    {
        for (const auto& Case : Cases)
        {
            Files.Delete(*AccountPath(Case.Credential));
            Files.Delete(*(Case.Ready + TEXT(".owner")));
            Files.Delete(*(Case.Ready + TEXT(".started")));
            Files.Delete(*(Case.Ready + TEXT(".retired")));
            Files.Delete(*(FPaths::ProjectSavedDir() / TEXT("RaidReceipts") /
                (Case.Raid.ToString(EGuidFormats::Digits) + TEXT("_1.sav"))));
        }
    };
    const auto SaveFixture = [&Cases, &Rooms]()
    {
        auto& Case = Cases.AddDefaulted_GetRef();
        auto* Account = URaidAccountSave::Create(Case.Credential);
        if (!Account) return false;
        Case.Raid = FGuid::NewGuid();
        Case.Ready = Rooms / (Case.Raid.ToString(EGuidFormats::Digits) + TEXT(".ready"));
        Account->LockedRaid = Case.Raid;
        Account->LockedSeat = 1;
        Account->LockedAtUtc = FDateTime::UtcNow() - FTimespan::FromMinutes(3);
        Account->LockedTicket = TEXT("recovery-test");
        auto& Sword = Account->LockedPack.AddDefaulted_GetRef();
        Sword.ItemID = TEXT("SurveyBlade");
        auto* Profile = NewObject<URuinsQuestSave>();
        return UGameplayStatics::SaveGameToMemory(Profile, Account->CampData)
            && Account->Save(Case.Credential, true);
    };
    if (!TestTrue(TEXT("Prepared pre-start case"), SaveFixture())) return false;
    const FRecoveryCase Unstarted = Cases.Last();
    auto* Account = URaidAccountSave::Load(Unstarted.Credential);
    if (!TestNotNull(TEXT("Original lobby lock survives reload"), Account)) return false;
    const FString Pid = FString::Printf(TEXT("%u"), FPlatformProcess::GetCurrentProcessId());
    TestTrue(TEXT("Publish live owner"), FFileHelper::SaveStringToFile(Pid, *(Unstarted.Ready + TEXT(".owner"))));
    TestTrue(TEXT("Restart observes live child"), Account->RecoverPack(Unstarted.Credential, false));
    TestTrue(TEXT("Live child retains the lock"), Account->LockedRaid.IsValid());
    Files.Delete(*(Unstarted.Ready + TEXT(".owner")));
    TestTrue(TEXT("Abandoned unstarted room refunds"), Account->RecoverPack(Unstarted.Credential, false));
    Account = URaidAccountSave::Load(Unstarted.Credential);
    if (!TestNotNull(TEXT("Reload refunded profile"), Account)) return false;
    const auto* Refunded = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(Account->CampData));
    TestTrue(TEXT("Exactly one original stack restored"), Refunded && Refunded->PackItems.Num() == 1);
    TestFalse(TEXT("Refund removed lock"), Account->LockedRaid.IsValid());

    if (!TestTrue(TEXT("Prepared started case"), SaveFixture())) return false;
    const FRecoveryCase Started = Cases.Last();
    Account = URaidAccountSave::Load(Started.Credential);
    if (!TestNotNull(TEXT("Reload started profile"), Account)) return false;
    TestTrue(TEXT("Publish durable start"), FFileHelper::SaveStringToFile(TEXT("STARTED"), *(Started.Ready + TEXT(".started"))));
    TestTrue(TEXT("Started crash is held for recovery"), Account->RecoverPack(Started.Credential, false));
    TestTrue(TEXT("Started crash retains lock"), Account->LockedRaid.IsValid());
    TestTrue(TEXT("Started crash records pending issue"), Account->bRecoveryPending && !Account->RecoveryIssue.IsEmpty());
    const auto* Failed = URaidExtractionReceipt::Load(Started.Raid, 1);
    TestNull(TEXT("Started crash does not fabricate a settlement"), Failed);

    if (!TestTrue(TEXT("Prepared extracted case"), SaveFixture())) return false;
    const FRecoveryCase Extracted = Cases.Last();
    Account = URaidAccountSave::Load(Extracted.Credential);
    if (!TestNotNull(TEXT("Reload extracted profile"), Account)) return false;
    auto* Receipt = NewObject<URaidExtractionReceipt>();
    Receipt->RaidId = Extracted.Raid;
    Receipt->AccountId = Account->AccountId;
    Receipt->Seat = 1;
    Receipt->ClaimTicket = Account->LockedTicket;
    Receipt->Outcome = uint8(EExtractionResult::Extracted);
    auto& Loot = Receipt->ExtractedItems.AddDefaulted_GetRef();
    Loot.ItemID = TEXT("RuinsShard");
    Loot.StackCount = 3;
    TestTrue(TEXT("Publish receipt before simulated lobby crash"), Receipt->SaveOnce());
    TestTrue(TEXT("Recovery replays persisted settlement"), Account->RecoverPack(Extracted.Credential, false));
    Account = URaidAccountSave::Load(Extracted.Credential);
    if (!TestNotNull(TEXT("Reload replayed profile"), Account)) return false;
    TestTrue(TEXT("A second replay is accepted"), Account->ApplyResult(Extracted.Credential, *Receipt));
    TestEqual(TEXT("Loot is credited exactly once"), Account->PendingWarehouseLoot.Num(), 1);
    TestFalse(TEXT("Completed settlement removes lock"), Account->LockedRaid.IsValid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampInventoryDeltaTest, "Wangyi.Inventory.CampSnapshotDelta",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCampInventoryDeltaTest::RunTest(const FString&)
{
    FInventoryItem Unchanged;
    Unchanged.UID = 1;
    Unchanged.ItemID = TEXT("SurveyBlade");
    FInventoryItem Moved = Unchanged;
    Moved.UID = 2;
    FInventoryItem Removed = Unchanged;
    Removed.UID = 3;
    const TArray<FInventoryItem> Before = {Unchanged, Moved, Removed};
    Moved.GridX = 2;
    Moved.bRotated = true;
    FInventoryItem Added = Unchanged;
    Added.UID = 4;
    TArray<FInventoryItem> After = {Unchanged, Moved, Added};
    TArray<int32> RemovedUIDs;
    BuildCampItemDelta(Before, After, RemovedUIDs);
    TestEqual(TEXT("Only new and moved rows are sent"), After.Num(), 2);
    TestTrue(TEXT("Changed row retains grid and rotation"),
        After.ContainsByPredicate([](const FInventoryItem& Item){ return Item.UID == 2 && Item.GridX == 2 && Item.bRotated; }));
    TestTrue(TEXT("The delete is sent by UID"), RemovedUIDs.Num() == 1 && RemovedUIDs[0] == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidFinalSnapshotSettlementTest,
    "Wangyi.Inventory.RaidFinalSnapshotSettlement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidFinalSnapshotSettlementTest::RunTest(const FString&)
{
    FGuid Credential = FGuid::NewGuid();
    auto* Account = NewObject<URaidAccountSave>();
    Account->AccountId = FGuid::NewGuid();
    auto* Camp = NewObject<URuinsQuestSave>();
    FInventoryItem Brought;
    Brought.UID = 10; Brought.ItemID = TEXT("SurveyBlade"); Brought.StackCount = 1;
    Brought.GridX = 2; Brought.GridY = 1; Brought.bRotated = true; Brought.SlotIndex = INDEX_NONE;
    Camp->PackItems = {Brought};
    FInventoryItem OldSafe;
    OldSafe.UID = 20; OldSafe.ItemID = TEXT("StoneVest"); OldSafe.StackCount = 1;
    OldSafe.GridX = 0; OldSafe.GridY = 0; OldSafe.SlotIndex = INDEX_NONE;
    Camp->SafeItems = {OldSafe};
    if (!TestTrue(TEXT("Camp 存档可序列化"), UGameplayStatics::SaveGameToMemory(Camp, Account->CampData))) return false;
    const FGuid Raid = FGuid::NewGuid();
    Account->LockedRaid = Raid;
    Account->LockedSeat = 0;
    Account->LockedTicket = TEXT("ticket");
    Account->LockedPack = Camp->PackItems;
    Account->LockedSafe = Camp->SafeItems;

    auto* Receipt = NewObject<URaidExtractionReceipt>();
    Receipt->RaidId = Raid; Receipt->AccountId = Account->AccountId; Receipt->Seat = 0;
    Receipt->Outcome = uint8(EExtractionResult::Extracted); Receipt->ClaimTicket = TEXT("ticket");
    Receipt->bHasFinalSnapshot = true;
    FInventoryItem FinalBrought = Brought;
    FinalBrought.GridX = 1; FinalBrought.GridY = 2; FinalBrought.bRotated = false;
    FInventoryItem NewLoot;
    NewLoot.UID = 30; NewLoot.ItemID = TEXT("MistPearl"); NewLoot.StackCount = 2;
    NewLoot.GridX = 3; NewLoot.GridY = 1; NewLoot.SlotIndex = INDEX_NONE;
    Receipt->FinalPack = {FinalBrought, NewLoot};
    FInventoryItem FinalSafe;
    FinalSafe.UID = 40; FinalSafe.ItemID = TEXT("StoneVest"); FinalSafe.StackCount = 1;
    FinalSafe.GridX = 1; FinalSafe.GridY = 1; FinalSafe.SlotIndex = INDEX_NONE;
    Receipt->FinalSafe = {FinalSafe};
    Receipt->ExtractedItems = {NewLoot};

    TestTrue(TEXT("完整快照结算成功"), Account->ApplyResult(Credential, *Receipt));
    auto* Saved = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromMemory(Account->CampData));
    if (!TestNotNull(TEXT("结算后可读取营地存档"), Saved)) return false;
    TestEqual(TEXT("背包仍保留带入物品"), Saved->PackItems.Num(), 2);
    TestTrue(TEXT("背包保留 UID/坐标/旋转"), Saved->PackItems.ContainsByPredicate([](const FInventoryItem& Item)
    {
        return Item.UID == 10 && Item.GridX == 1 && Item.GridY == 2 && !Item.bRotated;
    }));
    TestTrue(TEXT("新战利品留在背包"), Saved->PackItems.ContainsByPredicate([](const FInventoryItem& Item)
    {
        return Item.UID == 30 && Item.GridX == 3;
    }));
    TestEqual(TEXT("保险箱保留最终布局"), Saved->SafeItems.Num(), 1);
    TestTrue(TEXT("保险箱坐标正确"), Saved->SafeItems[0].UID == 40 && Saved->SafeItems[0].GridX == 1);
    TestEqual(TEXT("不再自动进入待入库"), Account->PendingWarehouseLoot.Num(), 0);
    TestEqual(TEXT("只统计新战利品材料"), Account->RaidMaterials.FindRef(TEXT("MistPearl")), 2);
    TestEqual(TEXT("带入装备不重复统计"), Account->RaidMaterials.FindRef(TEXT("SurveyBlade")), 0);
    TestFalse(TEXT("结算后清除配装锁"), Account->LockedRaid.IsValid());
    TestTrue(TEXT("重复结算幂等"), Account->ApplyResult(Credential, *Receipt));
    IFileManager::Get().Delete(*AccountPath(Credential), false, true);
    return true;
}

#endif
