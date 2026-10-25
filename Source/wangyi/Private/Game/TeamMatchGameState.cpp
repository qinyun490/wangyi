#include "Game/TeamMatchGameState.h"
#include "Player/MatchPlayerState.h"
#include "Net/UnrealNetwork.h"

int32 ATeamMatchGameState::GetTeamScore(ETeam Team) const
{
    return Team == ETeam::T ? TScore : (Team == ETeam::CT ? CTScore : 0);
}

int32 ATeamMatchGameState::GetTeamPlayerCount(ETeam Team) const
{
    int32 Count = 0;
    for (APlayerState* Player : PlayerArray)
    {
        const AMatchPlayerState* PS = Cast<AMatchPlayerState>(Player);
        if (PS && PS->Team == Team && Team != ETeam::None) ++Count;
    }
    return Count;
}

void ATeamMatchGameState::SetTeamScore(ETeam Team, int32 NewScore)
{
    if (!HasAuthority() || Team == ETeam::None) return;
    if (Team == ETeam::T) TScore = FMath::Max(0, NewScore);
    else CTScore = FMath::Max(0, NewScore);
    OnRep_TeamScores();
    ForceNetUpdate();
}

void ATeamMatchGameState::AddTeamScore(ETeam Team, int32 Delta)
{
    SetTeamScore(Team, GetTeamScore(Team) + Delta);
}

void ATeamMatchGameState::OnRep_TeamScores() {}

void ATeamMatchGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATeamMatchGameState, TScore);
    DOREPLIFETIME(ATeamMatchGameState, CTScore);
    DOREPLIFETIME(ATeamMatchGameState, RoundNumber);
    DOREPLIFETIME(ATeamMatchGameState, RoundState);
    DOREPLIFETIME(ATeamMatchGameState, Characters);
    DOREPLIFETIME(ATeamMatchGameState, T_Characters);
    DOREPLIFETIME(ATeamMatchGameState, CT_Characters);
}