#include "Quests/CampResident.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Quests/CampNetworkComponent.h"
#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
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

    // 营地交互：从相机射线选择设施，只提交候选目标，服务器复验后执行业务。
    Interaction = CreateDefaultSubobject<UInteractionComponent>(TEXT("Interaction"));
    Interaction->TraceDistance = 240.f;
    // 营地业务请求：RPC 由本 Pawn 拥有的连接发送，服务器按连接解析账号。
    CampNetwork = CreateDefaultSubobject<UCampNetworkComponent>(TEXT("CampNetwork"));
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
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        PC->SetDeprecatedInputPitchScale(1.f);
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
    }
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

void ACampResident::BeginPlay()
{
    Super::BeginPlay();
    if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr)
        Quests->ClearRaidCampURL();
    if (Interaction && CampNetwork)
    {
        // 设施打开请求与营地业务命令共用一个序号空间，响应不会串号。
        Interaction->RequestIdAllocator.BindUObject(CampNetwork.Get(), &UCampNetworkComponent::AllocateRequestId);
        Interaction->OnInteractionRequested.AddUObject(this, &ACampResident::HandleInteractionRequested);
        CampNetwork->OnResponse.AddUObject(this, &ACampResident::HandleCampResponse);
    }
    if (IsLocallyControlled())
    {
        if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr)
            Quests->BindCampNetwork(CampNetwork);
    }
}

void ACampResident::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr)
        Quests->UnbindCampNetwork(CampNetwork);
    if (CampNetwork) CampNetwork->OnResponse.RemoveAll(this);
    if (Interaction)
    {
        Interaction->OnInteractionRequested.RemoveAll(this);
        Interaction->RequestIdAllocator.Unbind();
    }
    Super::EndPlay(Reason);
}

void ACampResident::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsLocallyControlled()) return;

    const double Now = GetWorld()->GetTimeSeconds();
    if (PendingStationRequest != 0 && Now >= PendingStationDeadline)
    {
        PendingStationRequest = 0;
        ShowCampNotice(TEXT("营地服务器响应超时，请重试"));
    }
    if (!CampNotice.IsEmpty() && Now >= CampNoticeUntil) CampNotice.Reset();

    if (!IsMatchingRaid() && !bClaimPending && FPlatformTime::Seconds() >= NextClaimPoll)
        PollRaidClaim();
    auto* PC = Cast<APlayerController>(Controller);
    const auto* HUD = CampHUD(Controller);
    if (Interaction) Interaction->SetInteractionEnabled(!HUD || !HUD->HasCampPanel());
    if (PC && (!HUD || !HUD->HasCampPanel()))
    {
        AddMovementInput(GetActorForwardVector(), int(PC->IsInputKeyDown(EKeys::W)) - int(PC->IsInputKeyDown(EKeys::S)));
        AddMovementInput(GetActorRightVector(), int(PC->IsInputKeyDown(EKeys::D)) - int(PC->IsInputKeyDown(EKeys::A)));
    }
}

ACampStation* ACampResident::FocusedStation() const
{
    return Interaction ? Cast<ACampStation>(Interaction->GetTarget()) : nullptr;
}

void ACampResident::Interact()
{
    if (!IsLocallyControlled() || !Interaction) return;
    // 客户端只提交候选目标；服务器复验距离、视线和设施授权后执行接口实现。
    Interaction->TryInteract();
}

void ACampResident::HandleInteractionRequested(int32 RequestId, AActor* Target)
{
    // 只有设施打开需要等待服务器回包；单机/监听服主机本地直接执行，不设等待。
    if (GetNetMode() != NM_Client || !Cast<ACampStation>(Target)) return;
    PendingStationRequest = RequestId;
    PendingStationDeadline = GetWorld()->GetTimeSeconds() + 6.0;
}

void ACampResident::HandleCampResponse(const FCampCommandResponse& Response)
{
    auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
    // 先应用快照（任务、仓库、余额），再打开界面，保证 UI 创建时读到的就是权威数据。
    const bool bDataReady = Quests && Quests->HandleCampNetworkResponse(Response);
    if (Response.Operation == ECampCommandType::OpenStation && Response.RequestId == PendingStationRequest)
    {
        PendingStationRequest = 0;
        if (Response.bSuccess && bDataReady && Response.Station != MAX_uint8)
            OpenLocalStation(ECampStationType(Response.Station));
        else
            ShowCampNotice(Response.Error.IsEmpty() ? FString(TEXT("无法打开设施")) : Response.Error);
    }
}

void ACampResident::OpenLocalStation(ECampStationType Station)
{
    auto* LocalHUD = CampHUD(Controller);
    if (!LocalHUD) return;

    if (Station == ECampStationType::Departure)
    {
        // 出发入口继续复用现有匹配逻辑，不在这里重写匹配算法。
        if (GetNetMode() == NM_Standalone && FParse::Param(FCommandLine::Get(), TEXT("SoloRaid")))
            UGameplayStatics::OpenLevel(this, TEXT("/Game/地图/遗迹/L_遗迹总图"));
        else if (GetNetMode() == NM_Client) ToggleRaidMatch();
        else UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));
        return;
    }
    if (LocalHUD->HasCampPanel()) return;
    LocalHUD->OpenStation(Station);
}

void ACampResident::ShowCampNotice(const FString& Text)
{
    // 服务器上的提示必须走 Client RPC 才能显示在远程玩家屏幕上。
    if (HasAuthority() && !IsLocallyControlled())
    {
        ClientCampNotice(Text);
        return;
    }
    CampNotice = Text;
    CampNoticeUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + 4.0 : 0.0;
}

void ACampResident::ClientCampNotice_Implementation(const FString& Text)
{
    CampNotice = Text;
    CampNoticeUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + 4.0 : 0.0;
}

void ACampResident::CloseCampStation()
{
    // 服务器据此清理设施授权；之后的资产修改必须重新靠近设施。
    if (CampNetwork && GetNetMode() == NM_Client) CampNetwork->NotifyStationClosed();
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
            : State == TEXT("queued") ? TEXT("正在匹配遗迹…") : TEXT("正在准备遗迹…");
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
        if (Quests && Quests->State)
            Quests->SetRaidCampURL(ACampResident::LobbyTravelURL(Quests->State->RaidAccountCredential));
        if (auto* PC = Cast<APlayerController>(Controller)) PC->ClientTravel(Parts[1], TRAVEL_Absolute);
    }
    else if (State == TEXT("cancelled")) MatchStatus = TEXT("已取消匹配");
    else if (State == TEXT("failed") || State == TEXT("expired")) MatchStatus = TEXT("房间准备失败，可再次匹配");
    else if (State == TEXT("busy")) MatchStatus = TEXT("匹配队列已满，请稍后再试");
    else if (State == TEXT("locked")) MatchStatus = TEXT("上局配装仍锁定，请等待结算");
    else if (State == TEXT("duplicate")) MatchStatus = TEXT("该账号已在匹配或准备房间");
    else if (State == TEXT("account_error")) MatchStatus = TEXT("账号读取或结算恢复失败，请稍后重试");
    else MatchStatus = TEXT("无法连接匹配服务");
}

void ACampResident::PollRaidClaim()
{
    NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
    auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
    if (!Quests || !Quests->State || Quests->State->PendingRaidClaims.IsEmpty()) return;
    // 只有已连接营地服务器的客户端才能结算；单机沿用本地流程。
    if (!Quests->UsesRemoteCamp() || !CampNetwork || bClaimPending) return;

    const auto& Claims = Quests->State->PendingRaidClaims;
    ClaimCursor %= Claims.Num();
    const FString Claim = Claims[ClaimCursor++];

    FCampCommandRequest Request;
    Request.Operation = ECampCommandType::ClaimRaidResult;
    Request.Claim = Claim;
    Request.RequestId = CampNetwork->AllocateRequestId();

    // 结算记录由服务器验证并幂等入账，客户端只更新本地待领取列表，不能自行加物品。
    const TWeakObjectPtr<ACampResident> WeakThis(this);
    bClaimPending = CampNetwork->SubmitCommand(Request,
        [WeakThis, Claim](const FCampCommandResponse& Response)
        {
            if (auto* Self = WeakThis.Get()) Self->HandleClaimResponse(Claim, Response);
        });
    if (!bClaimPending) ClaimStatus = TEXT("无法提交结算领取");
}

void ACampResident::HandleClaimResponse(const FString& Claim, const FCampCommandResponse& Response)
{
    bClaimPending = false;
    auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
    if (!Quests) return;

    if (Response.bSettled)
    {
        TArray<TPair<FName, int32>> Loot;
        const int32 Count = FMath::Min(Response.ClaimItems.Num(), Response.ClaimCounts.Num());
        for (int32 Index = 0; Index < Count; ++Index)
        {
            if (!Response.ClaimItems[Index].IsNone() && Response.ClaimCounts[Index] > 0)
                Loot.Emplace(Response.ClaimItems[Index], Response.ClaimCounts[Index]);
        }
        // 远端模式下这里只清理待领取记录并请求最新快照；物资已由服务器入账。
        if (!Quests->ImportRaidClaim(Claim, Loot))
        {
            ClaimStatus = TEXT("撤离记录待入仓，请检查仓库空间和存档");
            ClaimRetrySeconds = FMath::Min(60.f, ClaimRetrySeconds * 2.f);
            NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
            return;
        }
        ClaimRetrySeconds = 5.f;
        NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
        ClaimStatus = Loot.IsEmpty() ? TEXT("上局已结算") : TEXT("撤离战利品已结算");
        return;
    }

    // pending：保留待领取记录，按退避间隔继续重试；其他错误提示后同样保留记录。
    if (!Response.Error.IsEmpty() && Response.Error != TEXT("pending")) ClaimStatus = Response.Error;
    NextClaimPoll = FPlatformTime::Seconds() + ClaimRetrySeconds;
    ClaimRetrySeconds = FMath::Min(60.f, ClaimRetrySeconds * 2.f);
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
        const FString Prompt = Resident->GetInteraction()
            ? Resident->GetInteraction()->GetPrompt() : FString::Printf(TEXT("E  打开%s"), *Station->DisplayName());
        if (!Prompt.IsEmpty())
        {
            const float Width = FMath::Max(236.f, Prompt.Len() * 14.f + 32.f) * S;
            const float X = Canvas->SizeX * .5f - Width * .5f, Y = Canvas->SizeY * .76f;
            DrawRect(FLinearColor(.017,.025,.031,.92),X,Y,Width,42*S);
            DrawRect(FLinearColor(.65,.4,.14),X,Y,Width,S);
            DrawText(Prompt,FLinearColor(.97,.86,.66),X+16*S,Y+11*S,nullptr,1.1f*S);
        }
    }
    if (!Resident->GetCampNotice().IsEmpty())
    {
        const float S = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 720.f);
        const FString CampText = Resident->GetCampNotice();
        const float Width = FMath::Max(236.f, CampText.Len() * 13.f + 32.f) * S;
        const float X = Canvas->SizeX * .5f - Width * .5f;
        DrawRect(FLinearColor(.017,.025,.031,.92),X,96*S,Width,34*S);
        DrawText(CampText,FLinearColor(.96,.51,.28),X+14*S,104*S,nullptr,1.f*S);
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
