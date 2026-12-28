// 系统：UI-关卡解密 / 职责：密码箱滚轮面板（Slate）——4 个 0-9 循环滚轮，W/S 调当前位、A/D 移光标（夹住）、Enter 提交、Esc 取消；显示当前滚轮、已找到线索、剩余次数/锁死/已打开 / 信号：OnSubmit(四位数字串), OnCancel / 方法：Construct, OnKeyDown, WheelText, WheelBorderColor, WheelDigitColor, ClueText, StatusText, StatusColor, Submit, Cancel / 依赖：URuinsPuzzleSubsystem, FRuinsPasswordWheels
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
    FText WheelText(int32 Slot) const;
    FSlateColor WheelBorderColor(int32 Slot) const;
    FSlateColor WheelDigitColor(int32 Slot) const;
    FText ClueText(int32 Slot) const;
    FText StatusText() const;
    FSlateColor StatusColor() const;
    bool AcceptsInput() const;
    FReply Adjust(int32 Delta);
    FReply MoveCursor(int32 Delta);
    FReply Submit();
    void Cancel();
    FReply OnControlButton(int32 Action);
    FReply OnConfirmButton();
    FReply OnCancelButton();

    TWeakObjectPtr<URuinsPuzzleSubsystem> Puzzle;
    FRuinsPasswordSubmitted OnSubmit;
    FSimpleDelegate OnCancel;
    FRuinsPasswordWheels Wheels;
};
