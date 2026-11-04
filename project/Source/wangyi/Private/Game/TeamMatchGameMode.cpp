#include "Game/TeamMatchGameMode.h"
#include "Game/TeamMatchGameState.h"
#include "Characters/CombatPlayerCharacter.h"
#include "Player/MatchPlayerController.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"

ATeamMatchGameMode::ATeamMatchGameMode()
{
    DefaultPawnClass = ACombatPlayerCharacter::StaticClass();
    PlayerStateClass = AMatchPlayerState::StaticClass();
    GameStateClass = ATeamMatchGameState::StaticClass();
}

void ATeamMatchGameMode::BeginPlay()
{
    Super::BeginPlay();
    StartRound();
}

void ATeamMatchGameMode::OnPostLogin(AController* NewPlayer)
{
    Super::OnPostLogin(NewPlayer);
    AssignTeam(NewPlayer);
}

void ATeamMatchGameMode::AssignTeam(AController* Controller)
{
    AMatchPlayerState* PS = Controller ? Controller->GetPlayerState<AMatchPlayerState>() : nullptr;
    ATeamMatchGameState* GS = GetGameState<ATeamMatchGameState>();
    if (!PS || !GS || PS->Team != ETeam::None) return;
    PS->Team = GS->GetTeamPlayerCount(ETeam::T) <= GS->GetTeamPlayerCount(ETeam::CT) ? ETeam::T : ETeam::CT;
    PS->ForceNetUpdate();
}

void ATeamMatchGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
    Super::HandleDeath(DeadController, AttackController);
    if (AMatchPlayerState* PS = DeadController ? DeadController->GetPlayerState<AMatchPlayerState>() : nullptr)
    {
        ++PS->Death;
        PS->OnRep_Death();
        PS->ForceNetUpdate();
    }
    if (AttackController && AttackController != DeadController)
    {
        if (AMatchPlayerState* PS = AttackController->GetPlayerState<AMatchPlayerState>())
        {
            ++PS->Kills;
            PS->OnRep_Kills();
            PS->ForceNetUpdate();
        }
    }
    RefreshRoundState();
    CheckRoundEnd();
}

void ATeamMatchGameMode::RefreshRoundState()
{
    ATeamMatchGameState* GS = GetGameState<ATeamMatchGameState>();
    if (!GS) return;
    GS->RoundNumber = CurrentRound;
    GS->RoundState = RoundPhase == ERoundPhase::InProgress ? ERoundState::InProgress :
        (RoundPhase == ERoundPhase::RoundEnd ? ERoundState::RoundEnd : ERoundState::Warmup);
    GS->Characters.Reset();
    GS->T_Characters.Reset();
    GS->CT_Characters.Reset();
    for (TActorIterator<APlayerController> It(GetWorld()); It; ++It)
    {
        ACombatCharacter* Character = Cast<ACombatCharacter>(It->GetPawn());
        AMatchPlayerState* PS = It->GetPlayerState<AMatchPlayerState>();
        if (!IsValid(Character) || Character->Health <= 0.f || !PS) continue;
        GS->Characters.Add(Character);
        if (PS->Team == ETeam::T) GS->T_Characters.Add(Character);
        else if (PS->Team == ETeam::CT) GS->CT_Characters.Add(Character);
    }
    GS->ForceNetUpdate();
}

void ATeamMatchGameMode::StartRound()
{
    ++CurrentRound;
    RoundPhase = ERoundPhase::InProgress;
    for (TActorIterator<APlayerController> It(GetWorld()); It; ++It)
    {
        AssignTeam(*It);
        if (AMatchPlayerState* PS = It->GetPlayerState<AMatchPlayerState>())
        {
            PS->Money += RoundStartMoney;
            PS->ForceNetUpdate();
        }
        APawn* OldPawn = It->GetPawn();
        It->UnPossess();
        if (ACombatCharacter* Character = Cast<ACombatCharacter>(OldPawn))
        {
            if (IsValid(Character->CurrentWeapon) && Character->CurrentWeapon->GetOwner() == Character)
                Character->CurrentWeapon->Destroy();
        }
        if (IsValid(OldPawn)) OldPawn->Destroy();
        It->ChangeState(NAME_Playing);
        It->ClientGotoState(NAME_Playing);
        RestartPlayer(*It);
    }
    RefreshRoundState();
    GetWorldTimerManager().SetTimer(RoundTimerHandle, this, &ATeamMatchGameMode::RoundTimeUp, FMath::Max(0.1f, RoundTime), false);
}

void ATeamMatchGameMode::EndRound(ETeam Winner)
{
    if (RoundPhase != ERoundPhase::InProgress) return;
    RoundPhase = ERoundPhase::RoundEnd;
    if (ATeamMatchGameState* GS = GetGameState<ATeamMatchGameState>()) GS->AddTeamScore(Winner, 1);
    RefreshRoundState();
    GetWorldTimerManager().SetTimer(RoundTimerHandle, this, &ATeamMatchGameMode::StartRound, 3.f, false);
}

void ATeamMatchGameMode::RoundTimeUp()
{
    EndRound(ETeam::CT);
}

void ATeamMatchGameMode::CheckRoundEnd()
{
    if (RoundPhase != ERoundPhase::InProgress) return;
    ATeamMatchGameState* GS = GetGameState<ATeamMatchGameState>();
    if (!GS) return;
    // Solo testing or an empty opposing team must not award elimination wins.
    if (GS->GetTeamPlayerCount(ETeam::T) == 0 || GS->GetTeamPlayerCount(ETeam::CT) == 0) return;
    if (GS->T_Characters.IsEmpty() && !GS->CT_Characters.IsEmpty()) EndRound(ETeam::CT);
    else if (GS->CT_Characters.IsEmpty() && !GS->T_Characters.IsEmpty()) EndRound(ETeam::T);
    else if (GS->T_Characters.IsEmpty() && GS->CT_Characters.IsEmpty()) EndRound(ETeam::None);
}
void ATeamMatchGameMode::RestartPlayer(AController* NewPlayer)
{
    Super::RestartPlayer(NewPlayer);
    RefreshRoundState();
}