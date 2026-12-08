#include "Engine/GameViewportClient.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Quests/CampResident.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Characters/ExplorerLocomotion.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/CampStation.h"
#include "Quests/RuinsQuests.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Canvas.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/RuinsMapGameMode.h"
#include "TimerManager.h"

ACampResident::ACampResident()
{
    bReplicates = true;
    GetCapsuleComponent()->InitCapsuleSize(32,84);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    UExplorerLocomotion::ConfigureBody(*this, true);
    CreateDefaultSubobject<UExplorerLocomotion>(TEXT("ExplorerLocomotion"));
    auto* Eye=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eye->SetupAttachment(GetCapsuleComponent());Eye->SetRelativeLocation(FVector(0,0,65));
    Eye->bUsePawnControlRotation=true;Eye->FieldOfView=85;
    GetCharacterMovement()->MaxWalkSpeed=275;
    GetCharacterMovement()->MaxStepHeight=45;
}
bool ACampResident::IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const
{
    if (Cast<APlayerController>(RealViewer) && RealViewer != GetController()) return false;
    return Super::IsNetRelevantFor(RealViewer, ViewTarget, SrcLocation);
}

FString ACampResident::LobbyAddress()
{
    FString Server = TEXT("127.0.0.1:7777");
    FParse::Value(FCommandLine::Get(), TEXT("RaidLobbyUrl="), Server);
    return Server;
}

FString ACampResident::LobbyTravelURL(const FGuid& Credential)
{
    return LobbyAddress() + TEXT("?CampAccount=") + Credential.ToString(EGuidFormats::Digits);
}

static ACampHouseHUD* CampHUD(const AController* Controller)
{
    const auto* PC = Cast<APlayerController>(Controller);
    return PC && PC->IsLocalController() ? Cast<ACampHouseHUD>(PC->GetHUD()) : nullptr;
}

void ACampResident::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxisKey(EKeys::MouseX).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerYawInput(V);});
    Input->BindAxisKey(EKeys::MouseY).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerPitchInput(V);});
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACampResident::CampJump);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ACharacter::StopJumping);
    Input->BindKey(EKeys::F6, IE_Pressed, this, &ACampResident::ReconnectToRaid);
    Input->BindKey(EKeys::E,IE_Pressed,this,&ACampResident::Interact);
}
void ACampResident::CampJump()
{
    const auto* HUD = CampHUD(Controller);
    if (IsLocallyControlled() && (!HUD || !HUD->HasCampPanel())) Jump();
}

FString ACampResident::MatchEndpoint()
{
    const FURL Lobby(nullptr, *LobbyAddress(), TRAVEL_Absolute);
    const FString Host = Lobby.Host.IsEmpty() ? TEXT("127.0.0.1") : Lobby.Host;
    FString Endpoint = FString::Printf(TEXT("http://%s:7790"), *Host);
    FParse::Value(FCommandLine::Get(), TEXT("RaidMatchUrl="), Endpoint);
    Endpoint.RemoveFromEnd(TEXT("/"));
    return Endpoint + TEXT("/raid/match");
}

void ACampResident::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsLocallyControlled()) return;
    if (!IsMatchingRaid() && !bClaimPending && FPlatformTime::Seconds() >= NextClaimPoll)
        PollRaidClaim();
    auto* PC = Cast<APlayerController>(Controller);
    const auto* HUD = CampHUD(Controller);
    if (PC && (!HUD || !HUD->HasCampPanel()))
    {
        AddMovementInput(GetActorForwardVector(), int(PC->IsInputKeyDown(EKeys::W)) - int(PC->IsInputKeyDown(EKeys::S)));
        AddMovementInput(GetActorRightVector(), int(PC->IsInputKeyDown(EKeys::D)) - int(PC->IsInputKeyDown(EKeys::A)));
    }
}
ACampStation* ACampResident::FocusedStation() const
{
    const auto* HUD = CampHUD(Controller);
    if (!Controller || (HUD && HUD->HasCampPanel())) return nullptr;
    FVector Eye;
    FRotator Aim;
    Controller->GetPlayerViewPoint(Eye, Aim);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CampInteract), true, this);
    GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Aim.Vector() * 210.f, ECC_Visibility, Query);
    return Cast<ACampStation>(Hit.GetActor());
}

void ACampResident::Interact()
{
    if (!IsLocallyControlled()) return;
    const auto* Station = FocusedStation();
    if (!Station) return;
    if (GetNetMode() == NM_Client)
    {
        ServerInteractWithCamp();
        return;
    }
    OpenLocalStation(Station->StationType);
}

void ACampResident::ServerInteractWithCamp_Implementation()
{
    const auto* Station = FocusedStation();
    auto* Lobby = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    auto* PC = Cast<APlayerController>(Controller);
    if (!PC || !Station || !Lobby || !Lobby->HostsNetworkCamp() ||
        !Lobby->AuthorizeCampStation(PC, Station)) return;
    ClientOpenCampStation(Station->StationType);
}

void ACampResident::ClientOpenCampStation_Implementation(ECampStationType Station)
{
    OpenLocalStation(Station);
}

void ACampResident::OpenLocalStation(ECampStationType Station)
{
    auto* HUD = CampHUD(Controller);
    if (!HUD) return;
    if (Station == ECampStationType::Departure)
    {
        if (GetNetMode() == NM_Standalone && FParse::Param(FCommandLine::Get(), TEXT("SoloRaid")))
            UGameplayStatics::OpenLevel(this, TEXT("/Game/地图/遗迹/L_遗迹总图"));
        else if (GetNetMode() == NM_Client) ToggleRaidMatch();
        else UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));
        return;
    }

    auto Open = FSimpleDelegate::CreateWeakLambda(this, [this, Station]
    {
        auto* LocalHUD = CampHUD(Controller);
        if (!LocalHUD || LocalHUD->HasCampPanel()) return;
        switch (Station)
        {
        case ECampStationType::Board: LocalHUD->ShowBoard(); break;
        case ECampStationType::Craft: LocalHUD->OpenCommerce(ECampAction::Craft); break;
        case ECampStationType::Shop: LocalHUD->OpenCommerce(ECampAction::Buy); break;
        case ECampStationType::Storage: LocalHUD->OpenStorage(); break;
        default: break;
        }
    });
    auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
    if (Profile && Profile->UsesRemoteCamp()) Profile->RequestRemoteCamp(TEXT("view"), Open);
    else Open.ExecuteIfBound();
}

void ACampResident::ReconnectToRaid()
{
    if (IsMatchingRaid()) return;
    const auto* Quests = GetGameInstance()->GetSubsystem<URuinsQuests>();
    auto* PC = Cast<APlayerController>(Controller);
    if (!PC || !Quests || !Quests->State || Quests->State->LatestRaidReconnect.IsEmpty())
    {
        MatchStatus = TEXT("没有可重连的遗迹对局");
        return;
    }
    PC->ClientTravel(Quests->State->LatestRaidReconnect, TRAVEL_Absolute);
}

void ACampResident::ToggleRaidMatch()
{
    if (IsMatchingRaid())
    {
        bCancelRequested = true;
        ServerChangeCampMatch(MatchId, false);
        return;
    }

    MatchId = FGuid::NewGuid();
    bCancelRequested = false;
    MatchStatus = TEXT("正在连接匹配服务…");
    ServerChangeCampMatch(MatchId, true);
}

void ACampResident::ServerChangeCampMatch_Implementation(FGuid Id, bool bJoin)
{
    if (auto* Lobby = GetWorld()->GetAuthGameMode<AQuestHubMode>()) Lobby->RequestCampMatch(this, Id, bJoin);
}

void ACampResident::ClientCampMatchState_Implementation(FGuid Id, const FString& State)
{
    if (MatchId == Id && Id.IsValid()) ApplyMatchResponse(State);
}

void ACampResident::ApplyMatchResponse(const FString& State)
{
    if (State == TEXT("queued") || State == TEXT("starting"))
    {
        MatchStatus = bCancelRequested ? TEXT("正在取消匹配…")
            : State == TEXT("queued") ? TEXT("正在寻找队友…") : TEXT("三人已配齐，正在准备遗迹…");
        return;
    }

    MatchId.Invalidate();
    bCancelRequested = false;
    if (State.StartsWith(TEXT("ready|")))
    {
        TArray<FString> Parts;
        State.ParseIntoArray(Parts, TEXT("|"), false);
        auto* Quests = GetGameInstance()->GetSubsystem<URuinsQuests>();
        FGuid Raid, Ticket;
        if (Parts.Num() != 5 || !FGuid::ParseExact(Parts[2], EGuidFormats::Digits, Raid) ||
            Parts[3].Len() != 1 || !Parts[3].IsNumeric() || FCString::Atoi(*Parts[3]) > 2 ||
            !FGuid::ParseExact(Parts[4], EGuidFormats::Digits, Ticket) || !Quests ||
            !Quests->RememberRaidClaim(Parts[2] + TEXT("|") + Parts[3] + TEXT("|") + Parts[4],
                Parts[1].Replace(TEXT("?RaidTicket="), TEXT("?RaidReconnect="))))
        {
            MatchStatus = TEXT("无法保存结算凭证，未进入遗迹");
            return;
        }
        MatchStatus = TEXT("正在进入遗迹…");
        if (auto* PC = Cast<APlayerController>(Controller)) PC->ClientTravel(Parts[1], TRAVEL_Absolute);
    }
    else if (State == TEXT("cancelled")) MatchStatus = TEXT("已取消匹配");
    else if (State == TEXT("failed") || State == TEXT("expired")) MatchStatus = TEXT("房间准备失败，可再次匹配");
    else if (State == TEXT("busy")) MatchStatus = TEXT("匹配队列已满，请稍后再试");
    else MatchStatus = TEXT("无法连接匹配服务");
}

void ACampResident::PollRaidClaim()
{
    NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
    auto* Quests = GetGameInstance()->GetSubsystem<URuinsQuests>();
    if (!Quests || !Quests->State || Quests->State->PendingRaidClaims.IsEmpty()) return;
    const auto& Claims = Quests->State->PendingRaidClaims;
    ClaimCursor %= Claims.Num();
    const FString Claim = Claims[ClaimCursor++];
    auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(ACampResident::MatchEndpoint());
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("text/plain"));
    FString Message = TEXT("claim|") + Claim;
    if (Quests->State->RaidAccountCredential.IsValid())
        Message += TEXT("|") + Quests->State->RaidAccountCredential.ToString(EGuidFormats::Digits);
    Request->SetContentAsString(Message);
    Request->SetTimeout(5.f);
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this, Claim](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
    {
        bClaimPending = false;
        ClaimRetrySeconds = FMath::Min(60.f, ClaimRetrySeconds * 2.f);
        NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
        if (!bSuccess || !Response || Response->GetResponseCode() != 200) return;
        TArray<FString> Parts;
        Response->GetContentAsString().ParseIntoArray(Parts, TEXT("|"), false);
        if (Parts.IsEmpty() || Parts[0] != TEXT("settled")) return;
        TArray<TPair<FName, int32>> Loot;
        for (int32 Index = 1; Index < Parts.Num(); ++Index)
        {
            FString Name, Count;
            int32 Quantity = 0;
            if (!Parts[Index].Split(TEXT(":"), &Name, &Count) || Name.IsEmpty() ||
                !LexTryParseString(Quantity, *Count) || Quantity <= 0) return;
            Loot.Emplace(FName(*Name), Quantity);
        }
        auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
        if (!Profile || !Profile->ImportRaidClaim(Claim, Loot))
            ClaimStatus = TEXT("撤离记录待入仓，请检查仓库空间和存档");
        else
        {
            ClaimRetrySeconds = 5.f;
            NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
            ClaimStatus = Loot.IsEmpty() ? TEXT("上局已结算") : TEXT("撤离战利品已结算");
        }
    });
    bClaimPending = Request->ProcessRequest();
}

void ACampHouseHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Resident = Cast<ACampResident>(GetOwningPawn());
    if (!Canvas || !Resident) return;
    if (HasCampPanel()) return;
    const float StatusScale = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 720.f);
    if (!Resident->GetMatchStatus().IsEmpty())
    {
        const float X = Canvas->SizeX*.5f - 165.f*StatusScale;
        DrawRect(FLinearColor(.017,.025,.031,.92), X, 42*StatusScale, 330*StatusScale, 36*StatusScale);
        DrawText(Resident->GetMatchStatus(), FLinearColor(.97,.86,.66), X+14*StatusScale, 51*StatusScale, nullptr, StatusScale);
    }
    const auto* Quests = GetWorld()->GetGameInstance()->GetSubsystem<URuinsQuests>();
    if (!Resident->IsMatchingRaid() && Quests && Quests->State && !Quests->State->LatestRaidReconnect.IsEmpty())
        DrawText(TEXT("F6  重连上局"), FLinearColor(.97,.86,.66), 24*StatusScale,
            Canvas->SizeY - 48*StatusScale, nullptr, StatusScale);
    if (auto* Station = Resident->FocusedStation())
    {
        const float S = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 720.f);
        const float X = Canvas->SizeX * .5f - 118*S, Y = Canvas->SizeY * .76f;
        DrawRect(FLinearColor(.017,.025,.031,.92),X,Y,236*S,42*S);
        DrawRect(FLinearColor(.65,.4,.14),X,Y,236*S,S);
        DrawText(TEXT("E"),FLinearColor(1,.72,.31),X+15*S,Y+10*S,nullptr,1.1f*S);
        const FString Action = Station->StationType == ECampStationType::Departure ? FString(Resident->IsMatchingRaid() ? TEXT("取消匹配") : TEXT("匹配进入遗迹")) : FString::Printf(TEXT("打开%s"),*Station->DisplayName());
        DrawText(Action,FLinearColor(.97,.86,.66),X+49*S,Y+10*S,nullptr,1.1f*S);
    }
}


ACampConnectMode::ACampConnectMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = ACampConnectHUD::StaticClass();
    bStartPlayersAsSpectators = true;
}

void ACampConnectMode::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer) return;
    GetWorldTimerManager().SetTimerForNextTick(this, &ACampConnectMode::ShowProfiles);
}

void ACampConnectMode::ShowProfiles()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("SoloRaid"))) { Connect(); return; }
    auto* Viewport = GetWorld()->GetGameViewport();
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!Viewport || !PC || ProfilePanel.IsValid()) return;

    auto Buttons = SNew(SVerticalBox);
    Buttons->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("选择本地档案")))];
    for (const TCHAR* Slot : {TEXT("A"), TEXT("B"), TEXT("C")})
    {
        const FString Name(Slot);
        Buttons->AddSlot().AutoHeight().Padding(4)
        [
            SNew(SButton).Text(FText::FromString(TEXT("进入营地 · 档案 ") + Name))
            .OnClicked_Lambda([this, Name]
            {
                if (bConnecting) return FReply::Handled();
                auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
                if (Profile && Profile->SelectLocalCampProfile(Name)) Connect();
                else Status = TEXT("本地档案读取失败");
                return FReply::Handled();
            })
        ];
    }
    Buttons->AddSlot().AutoHeight()[SNew(STextBlock).Text_Lambda([this]{return FText::FromString(Status);})];
    SAssignNew(ProfilePanel, SBorder).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0,40))[Buttons];
    Viewport->AddViewportWidgetContent(ProfilePanel.ToSharedRef(),20);
    PC->bShowMouseCursor = true;
    PC->SetInputMode(FInputModeUIOnly());
}

void ACampConnectMode::EndPlay(const EEndPlayReason::Type Reason)
{
    if (ProfilePanel.IsValid())
        if (auto* Viewport = GetWorld()->GetGameViewport())
            Viewport->RemoveViewportWidgetContent(ProfilePanel.ToSharedRef());
    Super::EndPlay(Reason);
}

void ACampConnectMode::Connect()
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
    if (!PC || !PC->IsLocalController() || !Profile || !Profile->State || bConnecting) return;
    if (FParse::Param(FCommandLine::Get(), TEXT("SoloRaid")))
    {
        UGameplayStatics::OpenLevel(this, TEXT("/Game/地图/营地/L_营地"));
        return;
    }
    if (Profile->State->RaidAccountCredential.IsValid())
    {
        bConnecting = true;
        Status = TEXT("正在连接营地服务器…");
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
        PC->ClientTravel(ACampResident::LobbyTravelURL(Profile->State->RaidAccountCredential), TRAVEL_Absolute);
        return;
    }

    auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(ACampResident::MatchEndpoint());
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("text/plain"));
    Request->SetContentAsString(TEXT("register"));
    Request->SetTimeout(10.f);
    Status = TEXT("正在向营地创建存档…");
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
    {
        bConnecting = false;
        auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
        const FString Body = bSuccess && Response && Response->GetResponseCode() == 200
            ? Response->GetContentAsString() : FString();
        FGuid Credential;
        if (Profile && Body.StartsWith(TEXT("registered|")) &&
            FGuid::ParseExact(Body.Mid(11), EGuidFormats::Digits, Credential) &&
            Profile->RememberRaidAccount(Credential))
        {
            Connect();
        }
        else Status = TEXT("营地建档失败，请确认服务器已启动后重试");
    });
    bConnecting = Request->ProcessRequest();
    if (!bConnecting) Status = TEXT("无法连接营地服务");
}

void ACampConnectHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Mode = GetWorld()->GetAuthGameMode<ACampConnectMode>();
    auto* PC = GetOwningPlayerController();
    if (!Mode || !Canvas || !PC) return;

    const FString Text = Mode->Status.IsEmpty() ? TEXT("选择本地档案进入营地") : Mode->Status;
    DrawRect(FLinearColor(.02f,.035f,.045f), 0, 0, Canvas->SizeX, Canvas->SizeY);
    DrawText(TEXT("秘境迷踪"), FLinearColor(.98f,.84f,.61f), Canvas->SizeX*.36f, Canvas->SizeY*.39f, nullptr, 2.f);
    DrawText(Text, FLinearColor(.93f,.90f,.81f), Canvas->SizeX*.36f, Canvas->SizeY*.53f, nullptr, 1.2f);
}
