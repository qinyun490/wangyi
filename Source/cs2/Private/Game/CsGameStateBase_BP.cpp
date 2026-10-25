#include "Game/CsGameStateBase_BP.h"
#include "Player/CsPlayerState.h"
#include "Net/UnrealNetwork.h"

int32 ACsGameStateBase_BP::GetTeamScore(ETeam Team) const
{
    return Team == ETeam::T ? TScore : (Team == ETeam::CT ? CTScore : 0);
}

int32 ACsGameStateBase_BP::GetTeamPlayerCount(ETeam Team) const
{
    int32 Count = 0;
    for (APlayerState* Player : PlayerArray)
    {
        const ACsPlayerState* PS = Cast<ACsPlayerState>(Player);
        if (PS && PS->Team == Team && Team != ETeam::None) ++Count;
    }
    return Count;
}

void ACsGameStateBase_BP::SetTeamScore(ETeam Team, int32 NewScore)
{
    if (!HasAuthority() || Team == ETeam::None) return;
    if (Team == ETeam::T) TScore = FMath::Max(0, NewScore);
    else CTScore = FMath::Max(0, NewScore);
    OnRep_TeamScores();
    ForceNetUpdate();
}

void ACsGameStateBase_BP::AddTeamScore(ETeam Team, int32 Delta)
{
    SetTeamScore(Team, GetTeamScore(Team) + Delta);
}

void ACsGameStateBase_BP::OnRep_TeamScores() {}

void ACsGameStateBase_BP::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACsGameStateBase_BP, TScore);
    DOREPLIFETIME(ACsGameStateBase_BP, CTScore);
    DOREPLIFETIME(ACsGameStateBase_BP, RoundNumber);
    DOREPLIFETIME(ACsGameStateBase_BP, RoundState);
    DOREPLIFETIME(ACsGameStateBase_BP, Characters);
    DOREPLIFETIME(ACsGameStateBase_BP, T_Characters);
    DOREPLIFETIME(ACsGameStateBase_BP, CT_Characters);
}