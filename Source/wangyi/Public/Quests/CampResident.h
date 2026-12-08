#pragma once
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "Quests/CampStation.h"
#include "Quests/CampCommerce.h"
#include "Quests/CampNetworkTypes.h"
#include "CampResident.generated.h"

class UInteractionComponent;
class UCampNetworkComponent;

UCLASS(meta=(DisplayName="营地角色"))
class WANGYI_API ACampResident : public ACharacter
{
    GENERATED_BODY()
public:
    ACampResident();
    virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;
    static FString LobbyAddress();
    static FString MatchEndpoint();
    UFUNCTION(Client, Reliable) void ClientCampMatchState(FGuid Id, const FString& State);
    static FString LobbyTravelURL(const FGuid& Credential);
    const FString& GetMatchStatus() const { return MatchStatus.IsEmpty() ? ClaimStatus : MatchStatus; }
    bool IsMatchingRaid() const { return MatchId.IsValid(); }
    UFUNCTION(BlueprintPure, Category="营地角色", meta=(DisplayName="当前对准的设施")) class ACampStation* FocusedStation() const;
    UFUNCTION(BlueprintCallable, Category="营地角色", meta=(DisplayName="交互")) void Interact();

    UFUNCTION(BlueprintPure, Category="营地角色", meta=(DisplayName="交互组件")) UInteractionComponent* GetInteraction() const { return Interaction; }
    UFUNCTION(BlueprintPure, Category="营地角色", meta=(DisplayName="营地网络组件")) UCampNetworkComponent* GetCampNetwork() const { return CampNetwork; }
    /** 服务器返回的数据应用完成后，在客户端打开对应设施界面。 */
    void OpenLocalStation(ECampStationType Station);
    /** 营地相关的短暂提示（授权失败、超时等）。 */
    void ShowCampNotice(const FString& Text);
    const FString& GetCampNotice() const { return CampNotice; }
    /** 关闭设施界面时同步清理服务器侧交互授权。 */
    void CloseCampStation();
protected:
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION(Server, Reliable) void ServerChangeCampMatch(FGuid Id, bool bJoin);
    UFUNCTION(Client, Reliable) void ClientCampNotice(const FString& Text);
    void HandleCampResponse(const FCampCommandResponse& Response);
    void HandleInteractionRequested(int32 RequestId, AActor* Target);
    void HandleClaimResponse(const FString& Claim, const FCampCommandResponse& Response);
    void CampJump();
    void ReconnectToRaid();
    void ToggleRaidMatch();
    void PollRaidClaim();
    void ApplyMatchResponse(const FString& State);
    float ClaimRetrySeconds = 5.f;
    FString ClaimStatus;
    double NextClaimPoll = 0.;
    int32 ClaimCursor = 0;
    bool bClaimPending = false;
    FString MatchStatus;
    FGuid MatchId;
    bool bCancelRequested = false;
    UPROPERTY(VisibleAnywhere, Category="营地角色", meta=(DisplayName="交互组件"))
    TObjectPtr<UInteractionComponent> Interaction;
    UPROPERTY(VisibleAnywhere, Category="营地角色", meta=(DisplayName="营地网络组件"))
    TObjectPtr<UCampNetworkComponent> CampNetwork;
    int32 PendingStationRequest = 0;
    double PendingStationDeadline = 0.0;
    FString CampNotice;
    double CampNoticeUntil = 0.0;
    virtual void Tick(float DeltaSeconds) override;

};

UCLASS(meta=(DisplayName="营地交互提示"))
class WANGYI_API ACampHouseHUD : public AHUD
{
    GENERATED_BODY()
public:
    bool HasCampPanel() const { return Board.IsValid(); }
    void ShowBoard();
    void OpenStorage();
    void OpenCommerce(ECampAction Action);
    /** 按设施类型打开对应界面；属于表现层路由，不参与业务授权。 */
    void OpenStation(ECampStationType Station);
    void ReturnToHouse();
    virtual void DrawHUD() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    FString Notice;
    TSharedPtr<SWidget> Board;
};



UCLASS()
class ACampConnectHUD : public AHUD
{
    GENERATED_BODY()
    virtual void DrawHUD() override;
};

UCLASS()
class ACampConnectMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACampConnectMode();
    virtual void BeginPlay() override;
    void Connect();
    FString Status;
private:
    TSharedPtr<class SBorder> ProfilePanel;
    void ShowProfiles();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    bool bConnecting = false;
};


