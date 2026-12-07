#pragma once

#include "CoreMinimal.h"
#include "Game/RuinsMapGameMode.h"
#include "HAL/PlatformProcess.h"
#include "Quests/CampCommerce.h"
#include "QuestHubMode.generated.h"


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
    bool HostsNetworkCamp() const { return GetNetMode() == NM_DedicatedServer; }
    virtual void PreLogin(const FString& Options, const FString& Address,
        const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* Controller, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
    virtual void Logout(AController* Exiting) override;
    bool AuthorizeCampStation(APlayerController* Controller, const class ACampStation* Station);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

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
    };
    TArray<FPendingRaid> PendingRaids;
    struct FConnectedCampPlayer
    {
        FGuid Credential;
        uint8 Station = MAX_uint8;
        TWeakObjectPtr<const AActor> StationActor;
        TWeakObjectPtr<const APawn> Pawn;
        bool IsNearStation() const;
    };
    TMap<TWeakObjectPtr<APlayerController>, FConnectedCampPlayer> ConnectedCampPlayers;
    UPROPERTY(Transient) TMap<FGuid, TObjectPtr<class URaidAccountSave>> OnlineCampAccounts;
    URaidAccountSave* LoadCampAccount(const FGuid& Credential) const;
    void SetCampMatchResponse(const FGuid& Id, const FString& Response);
    const FConnectedCampPlayer* FindCampPlayer(const FGuid& Credential) const;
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
