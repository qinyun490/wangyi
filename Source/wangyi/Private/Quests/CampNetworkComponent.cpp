#include "Quests/CampNetworkComponent.h"
#include "Game/QuestHubMode.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UCampNetworkComponent::UCampNetworkComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
    // Server/Client RPC 需要组件参与复制，才能通过拥有者连接路由。
    SetIsReplicatedByDefault(true);
}

void UCampNetworkComponent::BeginPlay()
{
    Super::BeginPlay();
}

void UCampNetworkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelAll(TEXT("营地网络组件已销毁"));
    OnResponse.Clear();
    Super::EndPlay(EndPlayReason);
}

int32 UCampNetworkComponent::AllocateRequestId()
{
    return ++NextRequestId;
}

bool UCampNetworkComponent::SubmitCommand(const FCampCommandRequest& Request,
    TFunction<void(const FCampCommandResponse&)> OnComplete)
{
    AActor* Owner = GetOwner();
    const APawn* Pawn = Cast<APawn>(Owner);
    if (!Pawn || !Pawn->IsLocallyControlled() || !GetWorld()) return false;
    if (Request.RequestId <= 0 || Pending.Contains(Request.RequestId)) return false;

    FPendingCommand& Entry = Pending.Add(Request.RequestId);
    Entry.Operation = Request.Operation;
    Entry.ExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(1.f, RequestTimeoutSeconds);
    Entry.Complete = MoveTemp(OnComplete);

    // 服务器 RPC：执行位置由拥有该 Pawn 的连接决定，客户端无法伪造其他账号。
    ServerCampCommand(Request);
    return true;
}

void UCampNetworkComponent::ServerCampCommand_Implementation(FCampCommandRequest Request)
{
    AActor* Owner = GetOwner();
    APawn* Pawn = Cast<APawn>(Owner);
    APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    AQuestHubMode* Hub = GetWorld() ? GetWorld()->GetAuthGameMode<AQuestHubMode>() : nullptr;
    if (!Owner || !Owner->HasAuthority() || !Controller || !Hub) return;

    if (Request.Operation == ECampCommandType::CloseStation)
    {
        Hub->CloseCampFacility(Controller);
        FCampCommandResponse Response;
        Response.RequestId = Request.RequestId;
        Response.Operation = Request.Operation;
        Response.bSuccess = true;
        SendServerResponse(Request.RequestId, Response);
        return;
    }

    FCampCommandResponse Response = Hub->HandleCampCommand(Controller, Request);
    SendServerResponse(Request.RequestId, Response);
}

void UCampNetworkComponent::ServerCloseCampStation_Implementation()
{
    APawn* Pawn = Cast<APawn>(GetOwner());
    APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    AQuestHubMode* Hub = GetWorld() ? GetWorld()->GetAuthGameMode<AQuestHubMode>() : nullptr;
    if (Pawn && Pawn->HasAuthority() && Controller && Hub) Hub->CloseCampFacility(Controller);
}

void UCampNetworkComponent::SendServerResponse(int32 RequestId, const FCampCommandResponse& Response)
{
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority()) return;

    FCampCommandResponse Copy = Response;
    Copy.RequestId = RequestId;
    TArray<FCampCommandResponse> Chunks;
    SplitResponse(Copy, Chunks);
    for (const FCampCommandResponse& Chunk : Chunks) ClientCampCommandResult(Chunk);
}

void UCampNetworkComponent::NotifyStationClosed()
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (Pawn && Pawn->IsLocallyControlled()) ServerCloseCampStation();
}

void UCampNetworkComponent::ClientCampCommandResult_Implementation(FCampCommandResponse Response)
{
    if (Response.ChunkCount <= 1 || !Response.bHasSnapshot)
    {
        Deliver(Response);
        return;
    }

    TArray<FCampCommandResponse>* Chunks = Assembling.Find(Response.RequestId);
    if (!Chunks)
    {
        Chunks = &Assembling.Add(Response.RequestId);
        Chunks->SetNum(Response.ChunkCount);
        // 用 ChunkCount = 0 标记"尚未收到"，避免默认构造值被误认为已收齐。
        for (FCampCommandResponse& Slot : *Chunks) Slot.ChunkCount = 0;
    }
    if (!Chunks->IsValidIndex(Response.ChunkIndex)) return;
    (*Chunks)[Response.ChunkIndex] = Response;

    for (const FCampCommandResponse& Slot : *Chunks)
        if (Slot.ChunkCount != Response.ChunkCount) return;

    FCampCommandResponse Merged;
    if (MergeChunks(*Chunks, Merged))
    {
        Assembling.Remove(Response.RequestId);
        Deliver(Merged);
    }
}

void UCampNetworkComponent::Deliver(const FCampCommandResponse& Response)
{
    FPendingCommand Entry;
    const bool bHadCallback = Pending.RemoveAndCopyValue(Response.RequestId, Entry);
    // 先广播，让上层先把快照应用到本地缓存，再执行打开界面等完成回调。
    OnResponse.Broadcast(Response);
    if (bHadCallback && Entry.Complete) Entry.Complete(Response);
}

void UCampNetworkComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (Pending.IsEmpty() || !GetWorld()) return;

    const double Now = GetWorld()->GetTimeSeconds();
    TArray<int32> Expired;
    for (const auto& Pair : Pending)
        if (Pair.Value.ExpiresAt <= Now) Expired.Add(Pair.Key);

    for (const int32 RequestId : Expired)
    {
        FPendingCommand Entry;
        if (!Pending.RemoveAndCopyValue(RequestId, Entry)) continue;
        // 超时后丢弃未收齐的分页，避免长期占用内存。
        Assembling.Remove(RequestId);
        FCampCommandResponse Timeout;
        Timeout.RequestId = RequestId;
        Timeout.Operation = Entry.Operation;
        Timeout.bSuccess = false;
        Timeout.Error = TEXT("营地服务器响应超时");
        OnResponse.Broadcast(Timeout);
        if (Entry.Complete) Entry.Complete(Timeout);
    }
}

void UCampNetworkComponent::CancelAll(const FString& Reason)
{
    if (Pending.IsEmpty() && Assembling.IsEmpty()) return;
    Pending.Reset();
    Assembling.Reset();
}

void UCampNetworkComponent::SplitResponse(const FCampCommandResponse& Response,
    TArray<FCampCommandResponse>& OutChunks)
{
    OutChunks.Reset();
    if (!Response.bHasSnapshot)
    {
        OutChunks.Add(Response);
        return;
    }

    const FCampNetworkSnapshot& Snapshot = Response.Snapshot;
    const int32 Total = Snapshot.Warehouse.Num() + Snapshot.Pack.Num() + Snapshot.Safe.Num() +
        Snapshot.RemovedWarehouse.Num() + Snapshot.RemovedPack.Num() + Snapshot.RemovedSafe.Num();
    const int32 ChunkCount = FMath::Max(1, FMath::DivideAndRoundUp(Total, MaxElementsPerChunk));
    if (ChunkCount <= 1)
    {
        OutChunks.Add(Response);
        return;
    }

    int32 Warehouse = 0, Pack = 0, Safe = 0;
    int32 RemovedWarehouse = 0, RemovedPack = 0, RemovedSafe = 0;
    for (int32 Index = 0; Index < ChunkCount; ++Index)
    {
        FCampCommandResponse Chunk = Response;
        Chunk.ChunkIndex = Index;
        Chunk.ChunkCount = ChunkCount;
        Chunk.Snapshot.Warehouse.Reset();
        Chunk.Snapshot.Pack.Reset();
        Chunk.Snapshot.Safe.Reset();
        Chunk.Snapshot.RemovedWarehouse.Reset();
        Chunk.Snapshot.RemovedPack.Reset();
        Chunk.Snapshot.RemovedSafe.Reset();

        int32 Budget = MaxElementsPerChunk;
        auto CopyItems = [&Budget](const TArray<FInventoryItem>& Source, int32& Cursor, TArray<FInventoryItem>& Target)
        {
            while (Budget > 0 && Cursor < Source.Num())
            {
                Target.Add(Source[Cursor++]);
                --Budget;
            }
        };
        auto CopyRemoved = [&Budget](const TArray<int32>& Source, int32& Cursor, TArray<int32>& Target)
        {
            while (Budget > 0 && Cursor < Source.Num())
            {
                Target.Add(Source[Cursor++]);
                --Budget;
            }
        };
        CopyItems(Snapshot.Warehouse, Warehouse, Chunk.Snapshot.Warehouse);
        CopyRemoved(Snapshot.RemovedWarehouse, RemovedWarehouse, Chunk.Snapshot.RemovedWarehouse);
        CopyItems(Snapshot.Pack, Pack, Chunk.Snapshot.Pack);
        CopyRemoved(Snapshot.RemovedPack, RemovedPack, Chunk.Snapshot.RemovedPack);
        CopyItems(Snapshot.Safe, Safe, Chunk.Snapshot.Safe);
        CopyRemoved(Snapshot.RemovedSafe, RemovedSafe, Chunk.Snapshot.RemovedSafe);
        OutChunks.Add(MoveTemp(Chunk));
    }
}

bool UCampNetworkComponent::MergeChunks(const TArray<FCampCommandResponse>& Chunks,
    FCampCommandResponse& OutResponse)
{
    if (Chunks.IsEmpty()) return false;
    OutResponse = Chunks[0];
    OutResponse.ChunkIndex = 0;
    OutResponse.ChunkCount = 1;
    OutResponse.Snapshot.Warehouse.Reset();
    OutResponse.Snapshot.Pack.Reset();
    OutResponse.Snapshot.Safe.Reset();
    OutResponse.Snapshot.RemovedWarehouse.Reset();
    OutResponse.Snapshot.RemovedPack.Reset();
    OutResponse.Snapshot.RemovedSafe.Reset();
    for (const FCampCommandResponse& Chunk : Chunks)
    {
        if (Chunk.ChunkIndex < 0 || Chunk.ChunkIndex >= Chunks.Num()) return false;
        OutResponse.Snapshot.Warehouse.Append(Chunk.Snapshot.Warehouse);
        OutResponse.Snapshot.Pack.Append(Chunk.Snapshot.Pack);
        OutResponse.Snapshot.Safe.Append(Chunk.Snapshot.Safe);
        OutResponse.Snapshot.RemovedWarehouse.Append(Chunk.Snapshot.RemovedWarehouse);
        OutResponse.Snapshot.RemovedPack.Append(Chunk.Snapshot.RemovedPack);
        OutResponse.Snapshot.RemovedSafe.Append(Chunk.Snapshot.RemovedSafe);
    }
    return true;
}
