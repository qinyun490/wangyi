// 系统：角色-关卡解密 / 职责：密码输入面板的打开/关闭与提交处理——UIOnly 输入锁定、Esc 取消不消耗次数、正确后关闭面板并打开奖励容器 / 信号：无 / 方法：OpenPasswordPanel, ClosePasswordPanel, SubmitPasswordFromPanel / 依赖：ARuinsMapCharacter, URuinsPuzzleSubsystem, SRuinsPasswordPanel, ARuinsCryptexChest
// 挂载场景：ARuinsMapCharacter 的模块文件（宿主文件名 + 下划线 + 模块名）；仅单机/主机本地权威使用，联机未接

#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "UI/RuinsPasswordPanel.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

bool ARuinsMapCharacter::OpenPasswordPanel(ARuinsCryptexChest* Chest)
{
    if (!IsValid(Chest) || !HasAuthority()) return false;
    if (PasswordPanel.IsValid()) return PasswordChest.Get() == Chest;
    // 与仓库/战术地图互斥：同一时刻只允许一个全屏面板持有 UIOnly 输入。
    if (!CanControl() || bInventoryOpen || IsTacticalMapOpen()) return false;
    URuinsPuzzleSubsystem* Puzzle = GetWorld() ? GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>() : nullptr;
    if (!Puzzle || !Puzzle->CanEnterCode()) return false;
    APlayerController* PC = Cast<APlayerController>(GetController());
    ULocalPlayer* Local = PC ? PC->GetLocalPlayer() : nullptr;
    if (!PC || !Local || !Local->ViewportClient) return false;

    // 打开面板与打开仓库/地图同一套抑制：停移动、停瞄准/开火/跳跃、禁输入、显示鼠标。
    CancelItemUse();
    FireReleased();
    StopSprint();
    StopJumping();
    ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PasswordController = PC;
    PasswordChest = Chest;
    bCursorBeforePassword = PC->bShowMouseCursor;
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);
    if (MinimapPanel) MinimapPanel->SetVisibility(EVisibility::Collapsed);
    PasswordPanel = SNew(SRuinsPasswordPanel)
        .Puzzle(TWeakObjectPtr<URuinsPuzzleSubsystem>(Puzzle))
        .OnSubmit(FRuinsPasswordSubmitted::CreateUObject(this, &ARuinsMapCharacter::SubmitPasswordFromPanel))
        .OnCancel(FSimpleDelegate::CreateUObject(this, &ARuinsMapCharacter::ClosePasswordPanel, true));
    Local->ViewportClient->AddViewportWidgetForPlayer(Local, PasswordPanel.ToSharedRef(), 86);
    FInputModeUIOnly Input;
    Input.SetWidgetToFocus(PasswordPanel);
    Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Input);
    PC->bShowMouseCursor = true;
    return true;
}

void ARuinsMapCharacter::ClosePasswordPanel(bool bCancelled)
{
    if (!PasswordPanel.IsValid()) return;
    if (APlayerController* PC = PasswordController.Get())
    {
        if (ULocalPlayer* Local = PC->GetLocalPlayer())
            if (Local->ViewportClient)
                Local->ViewportClient->RemoveViewportWidgetForPlayer(Local, PasswordPanel.ToSharedRef());
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = bCursorBeforePassword;
    }
    PasswordPanel.Reset();
    PasswordController.Reset();
    PasswordChest.Reset();
    if (MinimapPanel) MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    // 取消(Esc/取消按钮)只关面板：没有调用 SubmitCode，尝试次数保持原样。
    if (bCancelled) ShowNotice(TEXT("已取消输入 · 密码尝试次数未消耗"));
}

void ARuinsMapCharacter::SubmitPasswordFromPanel(const FString& Code)
{
    ARuinsCryptexChest* Chest = PasswordChest.Get();
    URuinsPuzzleSubsystem* Puzzle = GetWorld() ? GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>() : nullptr;
    if (!HasAuthority() || !IsValid(Chest) || !Puzzle) return;
    const ERuinsPuzzleCodeResult Result = Puzzle->SubmitCode(Code);
    switch (Result)
    {
    case ERuinsPuzzleCodeResult::Correct:
        ShowNotice(TEXT("密码正确 · 密码箱已解锁"));
        ClosePasswordPanel(false);
        Chest->OpenVault(this);
        break;
    case ERuinsPuzzleCodeResult::Wrong:
        ShowNotice(FString::Printf(TEXT("密码错误 · 剩余 %d 次机会"), Puzzle->GetRemainingAttempts()));
        break;
    case ERuinsPuzzleCodeResult::Locked:
        ShowNotice(TEXT("密码错误次数用尽 · 密码箱已永久锁死"));
        break;
    case ERuinsPuzzleCodeResult::AlreadyOpen:
        ClosePasswordPanel(false);
        Chest->OpenVault(this);
        break;
    default:
        break; // Invalid：面板不会提交不足 4 位/非数字；即使提交也不消耗次数
    }
}
