#include "Quests/CampResident.h"
#include "Characters/ExplorerLocomotion.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/CampStation.h"
#include "Quests/RuinsQuests.h"
#include "GameFramework/GameModeBase.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Canvas.h"

ACampResident::ACampResident()
{
    GetCapsuleComponent()->InitCapsuleSize(32,84);
    UExplorerLocomotion::ConfigureBody(*this, true);
    CreateDefaultSubobject<UExplorerLocomotion>(TEXT("ExplorerLocomotion"));
    auto* Eye=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eye->SetupAttachment(GetCapsuleComponent());Eye->SetRelativeLocation(FVector(0,0,65));
    Eye->bUsePawnControlRotation=true;Eye->FieldOfView=85;
    GetCharacterMovement()->MaxWalkSpeed=275;
    GetCharacterMovement()->MaxStepHeight=45;
}
void ACampResident::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxisKey(EKeys::MouseX).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerYawInput(V);});
    Input->BindAxisKey(EKeys::MouseY).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerPitchInput(V);});
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACampResident::CampJump);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ACharacter::StopJumping);
    Input->BindKey(EKeys::E,IE_Pressed,this,&ACampResident::Interact);
}
void ACampResident::CampJump()
{
    const auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    if (Hub && !Hub->HasCampPanel()) Jump();
}

void ACampResident::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* PC = Cast<APlayerController>(Controller);
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    if (PC && Hub && !Hub->HasCampPanel())
    {
        AddMovementInput(GetActorForwardVector(), int(PC->IsInputKeyDown(EKeys::W)) - int(PC->IsInputKeyDown(EKeys::S)));
        AddMovementInput(GetActorRightVector(), int(PC->IsInputKeyDown(EKeys::D)) - int(PC->IsInputKeyDown(EKeys::A)));
    }
}
ACampStation* ACampResident::FocusedStation() const
{
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    if (!Controller || !Hub || Hub->HasCampPanel()) return nullptr;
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
    ACampStation* Station = FocusedStation();
    if (!Station) return;
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    GetCharacterMovement()->StopMovementImmediately();
    switch (Station->StationType)
    {
    case ECampStationType::Departure: UGameplayStatics::OpenLevel(this,TEXT("/Game/地图/遗迹/L_遗迹总图")); break;
    case ECampStationType::Board: Hub->ShowBoard(); break;
    case ECampStationType::Craft: Hub->OpenCommerce(ECampAction::Craft); break;
    case ECampStationType::Shop: Hub->OpenCommerce(ECampAction::Buy); break;
    case ECampStationType::Storage: Hub->OpenStorage(); break;
    }
}

void ACampHouseHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Resident = Cast<ACampResident>(GetOwningPawn());
    if (!Canvas || !Resident) return;
    if (auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>(); Hub && Hub->HasCampPanel()) return;
    if (auto* Station = Resident->FocusedStation())
    {
        const float S = FMath::Min(Canvas->SizeX / 1280.f, Canvas->SizeY / 720.f);
        const float X = Canvas->SizeX * .5f - 118*S, Y = Canvas->SizeY * .76f;
        DrawRect(FLinearColor(.017,.025,.031,.92),X,Y,236*S,42*S);
        DrawRect(FLinearColor(.65,.4,.14),X,Y,236*S,S);
        DrawText(TEXT("E"),FLinearColor(1,.72,.31),X+15*S,Y+10*S,nullptr,1.1f*S);
        const FString Action = Station->StationType == ECampStationType::Departure ? FString(TEXT("出发前往遗迹")) : FString::Printf(TEXT("打开%s"),*Station->DisplayName());
        DrawText(Action,FLinearColor(.97,.86,.66),X+49*S,Y+10*S,nullptr,1.1f*S);
    }
}

void ACampHouseHUD::ReturnToHouse()
{
    if (UWorld* World = GetWorld())
    {
        if (AQuestHubMode* Hub = World->GetAuthGameMode<AQuestHubMode>())
        {
            Hub->ReturnToHouse();
        }
    }
}

