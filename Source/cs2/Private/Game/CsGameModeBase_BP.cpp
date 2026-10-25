#include "Game/CsGameModeBase_BP.h"
#include "Game/CsGameStateBase_BP.h"
#include "Characters/CsPlayerCharacter.h"
#include "Player/CsPlayerController.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"

ACsGameModeBase_BP::ACsGameModeBase_BP()
{
    DefaultPawnClass = ACsPlayerCharacter::StaticClass();
    PlayerStateClass = ACsPlayerState::StaticClass();
    GameStateClass = ACsGameStateBase_BP::StaticClass();
}

void ACsGameModeBase_BP::BeginPlay()
{
    Super::BeginPlay();
    StartRound();
}

void ACsGameModeBase_BP::OnPostLogin(AController* NewPlayer)
{
    Super::OnPostLogin(NewPlayer);
    AssignTeam(NewPlayer);
}

void ACsGameModeBase_BP::AssignTeam(AController* Controller)
{
    ACsPlayerState* PS = Controller ? Controller->GetPlayerState<ACsPlayerState>() : nullptr;
    ACsGameStateBase_BP* GS = GetGameState<ACsGameStateBase_BP>();
    if (!PS || !GS || PS->Team != ETeam::None) return;
    PS->Team = GS->GetTeamPlayerCount(ETeam::T) <= GS->GetTeamPlayerCount(ETeam::CT) ? ETeam::T : ETeam::CT;
    PS->ForceNetUpdate();
}

void ACsGameModeBase_BP::HandleDeath(AController* DeadController, AController* AttackController)
{
    Super::HandleDeath(DeadController, AttackController);
    if (ACsPlayerState* PS = DeadController ? DeadController->GetPlayerState<ACsPlayerState>() : nullptr)
    {
        ++PS->Death;
        PS->OnRep_Death();
        PS->ForceNetUpdate();
    }
    if (AttackController && AttackController != DeadController)
    {
        if (ACsPlayerState* PS = AttackController->GetPlayerState<ACsPlayerState>())
        {
            ++PS->Kills;
            PS->OnRep_Kills();
            PS->ForceNetUpdate();
        }
    }
    RefreshRoundState();
    CheckRoundEnd();
}

void ACsGameModeBase_BP::RefreshRoundState()
{
    ACsGameStateBase_BP* GS = GetGameState<ACsGameStateBase_BP>();
    if (!GS) return;
    GS->RoundNumber = CurrentRound;
    GS->RoundState = RoundPhase == ERoundPhase::InProgress ? ERoundState::InProgress :
        (RoundPhase == ERoundPhase::RoundEnd ? ERoundState::RoundEnd : ERoundState::Warmup);
    GS->Characters.Reset();
    GS->T_Characters.Reset();
    GS->CT_Characters.Reset();
    for (TActorIterator<APlayerController> It(GetWorld()); It; ++It)
    {
        ACsCharacter* Character = Cast<ACsCharacter>(It->GetPawn());
        ACsPlayerState* PS = It->GetPlayerState<ACsPlayerState>();
        if (!IsValid(Character) || Character->Health <= 0.f || !PS) continue;
        GS->Characters.Add(Character);
        if (PS->Team == ETeam::T) GS->T_Characters.Add(Character);
        else if (PS->Team == ETeam::CT) GS->CT_Characters.Add(Character);
    }
    GS->ForceNetUpdate();
}

void ACsGameModeBase_BP::StartRound()
{
    ++CurrentRound;
    RoundPhase = ERoundPhase::InProgress;
    for (TActorIterator<APlayerController> It(GetWorld()); It; ++It)
    {
        AssignTeam(*It);
        if (ACsPlayerState* PS = It->GetPlayerState<ACsPlayerState>())
        {
            PS->Money += RoundStartMoney;
            PS->ForceNetUpdate();
        }
        APawn* OldPawn = It->GetPawn();
        It->UnPossess();
        if (ACsCharacter* Character = Cast<ACsCharacter>(OldPawn))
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
    GetWorldTimerManager().SetTimer(RoundTimerHandle, this, &ACsGameModeBase_BP::RoundTimeUp, FMath::Max(0.1f, RoundTime), false);
}

void ACsGameModeBase_BP::EndRound(ETeam Winner)
{
    if (RoundPhase != ERoundPhase::InProgress) return;
    RoundPhase = ERoundPhase::RoundEnd;
    if (ACsGameStateBase_BP* GS = GetGameState<ACsGameStateBase_BP>()) GS->AddTeamScore(Winner, 1);
    RefreshRoundState();
    GetWorldTimerManager().SetTimer(RoundTimerHandle, this, &ACsGameModeBase_BP::StartRound, 3.f, false);
}

void ACsGameModeBase_BP::RoundTimeUp()
{
    EndRound(ETeam::CT);
}

void ACsGameModeBase_BP::CheckRoundEnd()
{
    if (RoundPhase != ERoundPhase::InProgress) return;
    ACsGameStateBase_BP* GS = GetGameState<ACsGameStateBase_BP>();
    if (!GS) return;
    // Solo testing or an empty opposing team must not award elimination wins.
    if (GS->GetTeamPlayerCount(ETeam::T) == 0 || GS->GetTeamPlayerCount(ETeam::CT) == 0) return;
    if (GS->T_Characters.IsEmpty() && !GS->CT_Characters.IsEmpty()) EndRound(ETeam::CT);
    else if (GS->CT_Characters.IsEmpty() && !GS->T_Characters.IsEmpty()) EndRound(ETeam::T);
    else if (GS->T_Characters.IsEmpty() && GS->CT_Characters.IsEmpty()) EndRound(ETeam::None);
}
void ACsGameModeBase_BP::RestartPlayer(AController* NewPlayer)
{
    Super::RestartPlayer(NewPlayer);
    RefreshRoundState();
}