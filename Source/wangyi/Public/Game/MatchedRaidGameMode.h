#pragma once

#include "Game/RuinsMapGameMode.h"
#include "Game/RaidExtractionReceipt.h"
#include "GameFramework/PlayerController.h"
#include "MatchedRaidGameMode.generated.h"

UCLASS()
class AMatchedRaidPlayerController : public APlayerController
{
    GENERATED_BODY()
    virtual void PawnLeavingGame() override;
public:
    UFUNCTION(Client, Reliable)
    void ClientPrepareRaidSpawn(FName GridName, int32 PreloadRadius);
    FName PendingClientSpawnGrid;
    int32 PendingClientSpawnRadius = 1;
    FName LastSpawnStage;
};

UCLASS(Config=Game)
class WANGYI_API AMatchedRaidGameMode : public ARuinsMapGameMode
{
    GENERATED_BODY()

public:
    
    AMatchedRaidGameMode();
    bool RetainDisconnectedPawn(APlayerController* Controller);
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void AdvanceRun(float DeltaSeconds) override;
    virtual ACombatCharacter* GetRunPlayer() const override;
    virtual ACombatCharacter* FindRaidTarget(FVector Origin) const override;
    virtual bool IsActiveRaidPlayer(const ACombatCharacter* Player) const override;
    virtual void HandleDeath(AController* DeadController, AController* AttackController) override;
    virtual void Logout(AController* Exiting) override;
    virtual void PreLogin(const FString& Options, const FString& Address,
        const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual FString InitNewPlayer(APlayerController* NewPlayerController,
        const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;

private:
    friend class FMatchedRaidExtractionTest;

    struct FParticipant
    {
        TWeakObjectPtr<class ARuinsMapCharacter> Pawn;
        EExtractionResult Outcome = EExtractionResult::Playing;
        float ExitProgress = 0.f;
        int32 Seat = INDEX_NONE;
        EExtractionResult PendingOutcome = EExtractionResult::Waiting;
        double ReconnectDeadline = 0.;
        double NextReceiptAttempt = 0.;
        TStrongObjectPtr<URaidExtractionReceipt> Receipt;

    };
    TArray<FParticipant> Participants;
    int32 FindReconnectSeat(const FString& Credential) const;
    void FinishParticipant(FParticipant& Participant, EExtractionResult Outcome);
    FGuid RaidId;
    TArray<FString> TicketsBySeat;
    TArray<FGuid> AccountsBySeat;
    FString ReadyFile;
    TSet<FString> AvailableTickets;
    TMap<FString, int32> SeatByTicket;
    TMap<TWeakObjectPtr<APlayerController>, int32> SeatByController;
    TSet<TWeakObjectPtr<APlayerController>> PendingSpawns;
    void SpawnReadySeats();
    /** 三名玩家入场后，等待出生区域加载与服务端生成的总超时。与网络入场超时分开。 */
    UPROPERTY(Config, EditDefaultsOnly, Category="出生", meta=(DisplayName="出生区域准备超时（秒）", ClampMin="10"))
    float SpawnPrepTimeout = 120.f;
    double JoinDeadline = 0.0;
    double SpawnPrepDeadline = 0.0;
    double EmptyDeadline = 0.0;
    bool bAdmittedGroup = false;
    int32 NextRequestSessionId = 1;
    int32 MatchRequestSessionId = 0;
    /** 本房间实际匹配人数：-RaidPlayerCount=1..3。 */
    int32 RaidPlayerCount = 3;
    /** 入场时各席位原有物品数量（背包+保险箱），按 ItemID 统计净增量。 */
    TArray<TMap<FName, int32>> InitialItemQuantities;

private:
    TArray<FName> SpawnCenters;
    TArray<TArray<FName>> SeatSpawnCells;
    TSet<FName> RequiredSpawnCells;
    void InitializeSpawnPreload();
    void RequestSpawnLevels();
    bool AreServerSpawnLevelsReady(int32 Seat) const;
    bool AreClientSpawnLevelsReady(const class UNetConnection* Connection, int32 Seat) const;
    bool IsSeatReadyToSpawn(APlayerController* Controller, int32 Seat,
        class APlayerStart*& OutStart, FName& OutStage);
    void ReportSpawnStage(APlayerController* Controller, int32 Seat, FName Stage);
    void LogSpawnDiagnostics(int32 Seat);
};
