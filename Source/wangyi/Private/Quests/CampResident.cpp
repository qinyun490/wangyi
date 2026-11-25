#include "Quests/CampResident.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/CampStation.h"
#include "Quests/RuinsQuests.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Canvas.h"

ACampResident::ACampResident()
{
    GetCapsuleComponent()->InitCapsuleSize(32,84);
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
    Input->BindKey(EKeys::E,IE_Pressed,this,&ACampResident::Interact);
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
    case ECampStationType::Departure: UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/L_Ruins_v009")); break;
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
    if (auto* Station = Resident->FocusedStation())
        DrawText(Station->StationType == ECampStationType::Departure ? FString(TEXT("E  出发前往遗迹")) : FString::Printf(TEXT("E  打开%s"), *Station->DisplayName()), FLinearColor(.98,.93,.79), 28, Canvas->SizeY-64, nullptr, 1.25f);
}

