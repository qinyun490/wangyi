// 系统：UI-关卡解密 / 职责：密码箱输入面板实现——Slate 声明式布局 + 键盘/鼠标输入 + 线索/次数/锁死显示 / 信号：见头文件 / 方法：见头文件 / 依赖：SRuinsPasswordPanel, URuinsPuzzleSubsystem, FCoreStyle, SButton, STextBlock
// 挂载场景：随 ARuinsMapCharacter::OpenPasswordPanel 创建，输入模式 UIOnly，Esc 取消不提交

#include "UI/RuinsPasswordPanel.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SRuinsPasswordPanel::Construct(const FArguments& InArgs)
{
    Puzzle = InArgs._Puzzle;
    OnSubmit = InArgs._OnSubmit;
    OnCancel = InArgs._OnCancel;

    const FLinearColor Gold(.83f, .60f, .31f, 1.f);
    const FLinearColor Ivory(.96f, .91f, .77f, 1.f);
    const FLinearColor Muted(.58f, .66f, .61f, 1.f);
    const FLinearColor Rim(.29f, .23f, .14f, 1.f);
    const FLinearColor SlotInk(.07f, .105f, .105f, 1.f);
    const FLinearColor PanelInk(.026f, .04f, .043f, 1.f);
    const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

    // 四个输入位 + 四个线索位（未知位显示下划线；线索只来自已拾取纸条）。
    TSharedRef<SUniformGridPanel> InputGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
    TSharedRef<SUniformGridPanel> ClueGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
    for (int32 Slot = 0; Slot < 4; ++Slot)
    {
        InputGrid->AddSlot(Slot, 0)
        [
            SNew(SBox).WidthOverride(64.f).HeightOverride(60.f)
            [
                SNew(SBorder).BorderImage(White).BorderBackgroundColor(Rim).Padding(FMargin(2.f))
                [
                    SNew(SBorder).BorderImage(White).BorderBackgroundColor(SlotInk)
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [
                        SNew(STextBlock)
                            .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::SlotText, Slot))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
                            .ColorAndOpacity(FSlateColor(Ivory))
                            .Justification(ETextJustify::Center)
                    ]
                ]
            ]
        ];
        ClueGrid->AddSlot(Slot, 0)
        [
            SNew(SBox).WidthOverride(46.f).HeightOverride(40.f)
            [
                SNew(SBorder).BorderImage(White).BorderBackgroundColor(SlotInk)
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(STextBlock)
                        .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::ClueText, Slot))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
                        .ColorAndOpacity(FSlateColor(Gold))
                        .Justification(ETextJustify::Center)
                ]
            ]
        ];
    }

    // 屏幕键盘：0-9、退格、确认（也可用物理键盘，见 OnKeyDown）。
    TSharedRef<SUniformGridPanel> Pad = SNew(SUniformGridPanel).SlotPadding(FMargin(4.f));
    static const TCHAR* Labels[12] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"),
        TEXT("7"), TEXT("8"), TEXT("9"), TEXT("退格"), TEXT("0"), TEXT("确认") };
    for (int32 Index = 0; Index < 12; ++Index)
    {
        TSharedRef<SButton> Key = SNew(SButton)
            .IsFocusable(false)
            .ButtonColorAndOpacity(FLinearColor(.10f, .15f, .15f, 1.f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(Labels[Index]))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
                    .ColorAndOpacity(FSlateColor(Ivory))
            ];
        if (Index == 9) Key->SetOnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnBackspaceButton));
        else if (Index == 11) Key->SetOnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnConfirmButton));
        else Key->SetOnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnDigitButton, Index < 9 ? Index + 1 : 0));
        Pad->AddSlot(Index % 3, Index / 3)
        [
            SNew(SBox).WidthOverride(98.f).HeightOverride(44.f)[ Key ]
        ];
    }

    ChildSlot
    [
        SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, .68f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBorder).BorderImage(White).BorderBackgroundColor(Rim).Padding(FMargin(2.f))
            [
                SNew(SBorder).BorderImage(White).BorderBackgroundColor(PanelInk).Padding(FMargin(34.f, 24.f, 34.f, 20.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("密码箱"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
                            .ColorAndOpacity(FSlateColor(Gold))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("四位密码 · 每局最多输入三次")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 12)).ColorAndOpacity(FSlateColor(Muted))
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 6.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("输入")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Gold))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(SBox).WidthOverride(286.f)[ InputGrid ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("已找到的线索")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Gold))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(SBox).WidthOverride(214.f)[ ClueGrid ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 2.f)
                    [
                        SNew(STextBlock)
                            .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::StatusText))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
                            .ColorAndOpacity(TAttribute<FSlateColor>::CreateSP(this, &SRuinsPasswordPanel::StatusColor))
                            .Justification(ETextJustify::Center)
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 4.f)
                    [
                        Pad
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
                    [
                        SNew(SBox).WidthOverride(150.f).HeightOverride(38.f)
                        [
                            SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(FLinearColor(.16f, .10f, .08f, 1.f))
                                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                                .OnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnCancelButton))
                            [
                                SNew(STextBlock).Text(FText::FromString(TEXT("取消 (Esc)")))
                                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Ivory))
                            ]
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("键盘 0-9 输入 · Backspace 退格 · Enter 确认 · Esc 取消")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FSlateColor(Muted))
                    ]
                ]
            ]
        ]
    ];
}

bool SRuinsPasswordPanel::AcceptsInput() const
{
    const URuinsPuzzleSubsystem* Sub = Puzzle.Get();
    return Sub && Sub->CanEnterCode();
}

FText SRuinsPasswordPanel::SlotText(int32 Slot) const
{
    const bool bTyped = Entry.Digits.IsValidIndex(Slot);
    return FText::FromString(bTyped ? FString::Chr(Entry.Digits[Slot]) : FString(TEXT("_")));
}

FText SRuinsPasswordPanel::ClueText(int32 Slot) const
{
    const URuinsPuzzleSubsystem* Sub = Puzzle.Get();
    const int32 Digit = Sub ? Sub->GetKnownDigit(Slot) : -1;
    return FText::FromString(Digit >= 0 && Digit <= 9 ? FString::Chr(TCHAR('0' + Digit)) : FString(TEXT("_")));
}

FText SRuinsPasswordPanel::StatusText() const
{
    const URuinsPuzzleSubsystem* Sub = Puzzle.Get();
    return FText::FromString(Sub ? Sub->GetStatusText() : FString(TEXT("谜题尚未初始化")));
}

FSlateColor SRuinsPasswordPanel::StatusColor() const
{
    const URuinsPuzzleSubsystem* Sub = Puzzle.Get();
    if (Sub && Sub->IsLocked()) return FSlateColor(FLinearColor(1.f, .38f, .28f, 1.f));
    if (Sub && Sub->IsOpened()) return FSlateColor(FLinearColor(.55f, .93f, .70f, 1.f));
    return FSlateColor(FLinearColor(.96f, .91f, .77f, 1.f));
}

FReply SRuinsPasswordPanel::TypeDigit(int32 Digit)
{
    if (AcceptsInput()) Entry.Append(Digit);
    return FReply::Handled();
}

FReply SRuinsPasswordPanel::Backspace()
{
    if (AcceptsInput()) Entry.Backspace();
    return FReply::Handled();
}

FReply SRuinsPasswordPanel::Submit()
{
    // 保持面板存活到回调返回：OnSubmit 可能关闭面板并释放最后一个引用。
    const TSharedRef<SRuinsPasswordPanel> KeepAlive = SharedThis(this);
    if (AcceptsInput() && Entry.IsComplete())
    {
        const FString Code = Entry.Digits;
        Entry.Clear();
        OnSubmit.ExecuteIfBound(Code);
    }
    return FReply::Handled();
}

void SRuinsPasswordPanel::Cancel()
{
    const TSharedRef<SRuinsPasswordPanel> KeepAlive = SharedThis(this);
    // 取消只关面板：不调用子系统 SubmitCode，因此不消耗次数。
    OnCancel.ExecuteIfBound();
}

FReply SRuinsPasswordPanel::OnDigitButton(int32 Digit) { return TypeDigit(Digit); }
FReply SRuinsPasswordPanel::OnBackspaceButton() { return Backspace(); }
FReply SRuinsPasswordPanel::OnConfirmButton() { return Submit(); }
FReply SRuinsPasswordPanel::OnCancelButton() { Cancel(); return FReply::Handled(); }

FReply SRuinsPasswordPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
    const FKey Key = InKeyEvent.GetKey();
    if (Key == EKeys::Escape)
    {
        if (!InKeyEvent.IsRepeat()) Cancel();
        return FReply::Handled();
    }
    if (Key == EKeys::BackSpace)
    {
        if (!InKeyEvent.IsRepeat()) Backspace();
        return FReply::Handled();
    }
    if (Key == EKeys::Enter)
    {
        if (!InKeyEvent.IsRepeat()) Submit();
        return FReply::Handled();
    }
    static const FKey NumberKeys[10] = { EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
        EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
    static const FKey PadKeys[10] = { EKeys::NumPadZero, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree,
        EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine };
    for (int32 Digit = 0; Digit < 10; ++Digit)
    {
        if (Key == NumberKeys[Digit] || Key == PadKeys[Digit])
        {
            if (!InKeyEvent.IsRepeat()) TypeDigit(Digit);
            return FReply::Handled();
        }
    }
    return FReply::Unhandled();
}
