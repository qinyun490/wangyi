#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Quests/CampNetworkTypes.h"
#include "CampNetworkComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCampCommandResponse, const FCampCommandResponse&);

/**
 * 营地网络组件，挂在 ACampResident 上。
 *
 * 客户端职责：
 * - 分配请求序号，提交 ServerCampCommand，按序号保存完成回调与超时；
 * - 接收 ClientCampCommandResult，合并分页快照后交给上层应用；
 * - 地图切换、Pawn 销毁或断线时清空等待中的请求。
 *
 * 服务器职责：
 * - 只信任 RPC 所属连接上的 Pawn/Controller，账号身份由 AQuestHubMode 的
 *   ConnectedCampPlayers 解析，客户端不能指定其他玩家；
 * - 把请求交给 AQuestHubMode 的权威业务网关，再把结果定向发回所属客户端。
 */
UCLASS(ClassGroup=(Custom), meta=(DisplayName="营地网络组件", BlueprintSpawnableComponent))
class WANGYI_API UCampNetworkComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UCampNetworkComponent();

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** 客户端请求序号。设施打开请求也使用同一序号空间，避免回包串号。 */
    int32 AllocateRequestId();

    /**
     * 客户端提交营地命令。OnComplete 在响应应用之后调用（可能用于刷新 UI）。
     * 返回 false 表示当前不是本机控制的客户端或参数无效。
     */
    bool SubmitCommand(const FCampCommandRequest& Request,
        TFunction<void(const FCampCommandResponse&)> OnComplete = {});

    /** 服务器把权威结果分页后定向发回所属客户端。 */
    void SendServerResponse(int32 RequestId, const FCampCommandResponse& Response);

    /** 客户端关闭设施界面时通知服务器清理交互授权。 */
    void NotifyStationClosed();

    /** 清空本地等待中的请求，不触发回调（用于 Pawn 销毁、地图切换）。 */
    void CancelAll(const FString& Reason);

    /** 每个分页最多携带的元素数量（物品 + 删除项），限制单条可靠 RPC 的大小。 */
    static constexpr int32 MaxElementsPerChunk = 96;

    /** 客户端收到完整响应后广播；上层据此应用快照并打开界面。 */
    FOnCampCommandResponse OnResponse;

    /** 把响应拆成有界分页；没有快照的响应原样返回。 */
    static void SplitResponse(const FCampCommandResponse& Response, TArray<FCampCommandResponse>& OutChunks);
    /** 合并分页；返回 false 表示分页缺失或顺序不完整。 */
    static bool MergeChunks(const TArray<FCampCommandResponse>& Chunks, FCampCommandResponse& OutResponse);

    /** 请求超时，单位秒。 */
    UPROPERTY(EditAnywhere, Category="营地网络", meta=(DisplayName="请求超时"))
    float RequestTimeoutSeconds = 6.f;

private:
    UFUNCTION(Server, Reliable)
    void ServerCampCommand(FCampCommandRequest Request);

    UFUNCTION(Server, Reliable)
    void ServerCloseCampStation();

    UFUNCTION(Client, Reliable)
    void ClientCampCommandResult(FCampCommandResponse Response);

    void Deliver(const FCampCommandResponse& Response);

    struct FPendingCommand
    {
        ECampCommandType Operation = ECampCommandType::View;
        double ExpiresAt = 0.0;
        TFunction<void(const FCampCommandResponse&)> Complete;
    };

    TMap<int32, FPendingCommand> Pending;
    TMap<int32, TArray<FCampCommandResponse>> Assembling;
    int32 NextRequestId = 0;
};
