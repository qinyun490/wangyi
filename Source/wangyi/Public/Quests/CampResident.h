#pragma once
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "Quests/CampStation.h"
#include "Quests/CampCommerce.h"
#include "CampResident.generated.h"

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
protected:
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
private:
    UFUNCTION(Server, Reliable) void ServerInteractWithCamp();
    UFUNCTION(Server, Reliable) void ServerChangeCampMatch(FGuid Id, bool bJoin);
    UFUNCTION(Client, Reliable) void ClientOpenCampStation(ECampStationType Station);
    void OpenLocalStation(ECampStationType Station);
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
