#pragma once

#include "CoreMinimal.h"
#include "Game/RuinsMapGameMode.h"
#include "HAL/PlatformProcess.h"
#include "Quests/CampCommerce.h"
#include "Quests/CampNetworkTypes.h"
#include "Engine/LocalPlayer.h"
#include "QuestHubMode.generated.h"

// 安装版引擎的 Game 目标不识别专服模式。无界面监听进程只承载世界，不能占用玩家席位。
UCLASS()
class WANGYI_API URaidLocalPlayer : public ULocalPlayer
{
    GENERATED_BODY()
public:
    virtual bool SpawnPlayActor(const FString& URL, FString& OutError, UWorld* InWorld) override;
    static bool IsRoomHost(ENetMode Mode);
};


// 大厅负责遗迹排队、房间进程管理与玩家入场分配。
UCLASS(meta=(DisplayName="营地大厅游戏模式"))
class WANGYI_API AQuestHubMode : public AMatchGameMode
{
	GENERATED_BODY()

public:
    AQuestHubMode();
    void RequestCampMatch(class ACampResident* Resident, const FGuid& Id, bool bJoin);
    virtual void BeginPlay() override;
    UFUNCTION(BlueprintCallable,Category="营地", meta=(DisplayName="打开委托板")) void ShowBoard();
    UFUNCTION(BlueprintCallable,Category="营地", meta=(DisplayName="返回营地房间")) void ReturnToHouse();
    bool HasCampPanel() const;
    UFUNCTION(BlueprintCallable,Category="背包", meta=(DisplayName="打开仓库")) void OpenStorage();
    UFUNCTION(BlueprintCallable,Category="营地交易", meta=(DisplayName="打开营地交易界面")) void OpenCommerce(UPARAM(DisplayName="交易操作") ECampAction Action);
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    bool HostsNetworkCamp() const { return URaidLocalPlayer::IsRoomHost(GetNetMode()); }
    virtual void PreLogin(const FString& Options, const FString& Address,
        const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* Controller, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
    virtual void Logout(AController* Exiting) override;
    bool AuthorizeCampStation(APlayerController* Controller, const class ACampStation* Station);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    // ==== 营地 RPC 网关 ====
    // 已连接营地后的业务请求从这里进入权威业务层。账号身份只取 RPC 所属连接上的
    // ConnectedCampPlayers 记录，客户端提交的参数都要再次校验。
    FCampCommandResponse HandleCampCommand(APlayerController* Controller, const FCampCommandRequest& Request);
    FCampCommandResponse HandleRaidClaim(APlayerController* Controller, const FString& Claim, int32 RequestId);
    /** 设施交互打开：校验设施授权并一次性返回初始数据，避免额外一次往返。 */
    bool OpenCampFacility(class ACampResident* Resident, const class ACampStation* Station,
        FCampCommandResponse& OutResponse);
    /** 关闭设施界面：清理服务器侧交互授权，之后的业务请求必须重新靠近设施。 */
    void CloseCampFacility(APlayerController* Controller);

private:
    struct FPendingRaid
    {
        FGuid Id;
        FProcHandle Process;
        FString ReadyPath;
        int32 Port = 0;
        double Deadline = 0.0;
        bool bDispatched = false;
        TArray<FString> Tickets;
        TArray<FGuid> CampRequests;
        TArray<FGuid> Accounts;
        TArray<FGuid> AccountCredentials;
        int32 PlayerCount = 3;
    };
    TArray<FPendingRaid> PendingRaids;
    /** 营地服务器匹配人数；-RaidPlayerCount=1..3，默认 3。 */
    int32 RaidPlayerCount = 3;
    struct FConnectedCampPlayer
    {
        FGuid Credential;
        uint8 Station = MAX_uint8;
        TWeakObjectPtr<const AActor> StationActor;
        TWeakObjectPtr<const APawn> Pawn;
        // 最近处理过的请求号，用于拒绝重复提交（同号请求不会二次扣物/发奖）。
        TSet<int32> RecentRequests;
        TArray<int32> RecentRequestOrder;
        bool IsNearStation() const;
    };
    TMap<TWeakObjectPtr<APlayerController>, FConnectedCampPlayer> ConnectedCampPlayers;
    UPROPERTY(Transient) TMap<FGuid, TObjectPtr<class URaidAccountSave>> OnlineCampAccounts;
    URaidAccountSave* LoadCampAccount(const FGuid& Credential) const;
    void SetCampMatchResponse(const FGuid& Id, const FString& Response);
    const FConnectedCampPlayer* FindCampPlayer(const FGuid& Credential) const;
    bool RememberCampRequest(FConnectedCampPlayer& Player, int32 RequestId);
    bool IsCampOperationAllowed(uint8 Station, const FCampCommandRequest& Request, FString& OutError) const;
    struct FCampRequest
    {
        double ExpiresAt = 0.;
        FGuid AccountId;
        FGuid Credential;
        FString Response = TEXT("queued");
        TWeakObjectPtr<class ACampResident> Subscriber;
    };
    TMap<FGuid, FCampRequest> CampRequests;
    TArray<FGuid> CampQueue;
    TSharedPtr<class IHttpRouter> CampRouter;
    TSharedPtr<const struct FHttpRouteHandleInternal> CampRoute;
    void StartCampEndpoint();
    void MatchPrivateCamps(double Now);
    bool StartRaid(FPendingRaid& Raid);
    FTimerHandle MatchTimer;
    void UpdateMatchmaking();
    bool RecoverAccount(class URaidAccountSave& Account, const FGuid& Credential) const;
    void CloseRaid(FPendingRaid& Raid);
    bool LaunchRaid(FPendingRaid& Raid);

};
