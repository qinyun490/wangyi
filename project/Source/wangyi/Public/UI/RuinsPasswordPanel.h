// 系统：UI-关卡解密 / 职责：密码箱输入面板（Slate）——键盘/鼠标输入 4 位数字、退格、确认、取消；显示输入位、已找到线索、剩余次数/锁死 / 信号：OnSubmit(四位数字串), OnCancel / 方法：Construct, OnKeyDown, SlotText, ClueText, StatusText, Submit / 依赖：URuinsPuzzleSubsystem, FRuinsPasswordEntry
// 挂载场景：ARuinsMapCharacter::OpenPasswordPanel 以 FInputModeUIOnly 把本面板挂到本地玩家视口
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateColor.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"

class URuinsPuzzleSubsystem;

DECLARE_DELEGATE_OneParam(FRuinsPasswordSubmitted, const FString&);

class WANGYI_API SRuinsPasswordPanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SRuinsPasswordPanel) {}
        SLATE_ARGUMENT(TWeakObjectPtr<URuinsPuzzleSubsystem>, Puzzle)
        SLATE_EVENT(FRuinsPasswordSubmitted, OnSubmit)
        SLATE_EVENT(FSimpleDelegate, OnCancel)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
    FText SlotText(int32 Slot) const;
    FText ClueText(int32 Slot) const;
    FText StatusText() const;
    FSlateColor StatusColor() const;
    bool AcceptsInput() const;
    FReply TypeDigit(int32 Digit);
    FReply Backspace();
    FReply Submit();
    void Cancel();
    FReply OnDigitButton(int32 Digit);
    FReply OnBackspaceButton();
    FReply OnConfirmButton();
    FReply OnCancelButton();

    TWeakObjectPtr<URuinsPuzzleSubsystem> Puzzle;
    FRuinsPasswordSubmitted OnSubmit;
    FSimpleDelegate OnCancel;
    FRuinsPasswordEntry Entry;
};
