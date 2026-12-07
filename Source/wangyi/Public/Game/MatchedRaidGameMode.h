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
    void ClientPrepareRaidSpawn(FName GridName);
    FName PendingClientSpawnGrid;
    FName LastSpawnStage;
};

UCLASS()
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
    double JoinDeadline = 0.0;
    double EmptyDeadline = 0.0;
    bool bAdmittedGroup = false;
};
