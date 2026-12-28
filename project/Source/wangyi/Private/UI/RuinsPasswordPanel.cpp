// 系统：UI-关卡解密 / 职责：密码箱滚轮面板实现——Slate 声明式布局 + 滚轮增减/选位 + 线索/次数/锁死显示 / 信号：见头文件 / 方法：见头文件 / 依赖：SRuinsPasswordPanel, URuinsPuzzleSubsystem, FRuinsPasswordWheels, FCoreStyle, SButton, STextBlock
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
    Wheels.Reset();

    const FLinearColor Gold(.83f, .60f, .31f, 1.f);
    const FLinearColor Ivory(.96f, .91f, .77f, 1.f);
    const FLinearColor Muted(.58f, .66f, .61f, 1.f);
    const FLinearColor Rim(.29f, .23f, .14f, 1.f);
    const FLinearColor SlotInk(.07f, .105f, .105f, 1.f);
    const FLinearColor PanelInk(.026f, .04f, .043f, 1.f);
    const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

    // 四个滚轮：被选中的滚轮用 [d] + 金色边框高亮；下方标第 N 位。
    TSharedRef<SUniformGridPanel> WheelGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(6.f, 0.f));
    TSharedRef<SUniformGridPanel> ClueGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
    for (int32 Slot = 0; Slot < FRuinsPasswordWheels::Count; ++Slot)
    {
        WheelGrid->AddSlot(Slot, 0)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SBox).WidthOverride(64.f).HeightOverride(64.f)
                [
                    SNew(SBorder).BorderImage(White)
                        .BorderBackgroundColor(TAttribute<FSlateColor>::CreateSP(this, &SRuinsPasswordPanel::WheelBorderColor, Slot))
                        .Padding(FMargin(3.f))
                    [
                        SNew(SBorder).BorderImage(White).BorderBackgroundColor(SlotInk)
                            .HAlign(HAlign_Center).VAlign(VAlign_Center)
                        [
                            SNew(STextBlock)
                                .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::WheelText, Slot))
                                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
                                .ColorAndOpacity(TAttribute<FSlateColor>::CreateSP(this, &SRuinsPasswordPanel::WheelDigitColor, Slot))
                                .Justification(ETextJustify::Center)
                        ]
                    ]
                ]
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
            [
                SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("第 %d 位"), Slot + 1)))
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FSlateColor(Muted))
            ]
        ];
        // 已找到的线索位：未知显示下划线，已揭示显示数字（来自已拾取纸条）。
        ClueGrid->AddSlot(Slot, 0)
        [
            SNew(SBox).WidthOverride(64.f).HeightOverride(46.f)
            [
                SNew(SBorder).BorderImage(White).BorderBackgroundColor(Rim).Padding(FMargin(1.f))
                [
                    SNew(SBorder).BorderImage(White).BorderBackgroundColor(SlotInk)
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [
                            SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("第 %d 位"), Slot + 1)))
                                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Muted))
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [
                            SNew(STextBlock)
                                .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::ClueText, Slot))
                                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
                                .ColorAndOpacity(FSlateColor(Gold))
                                .Justification(ETextJustify::Center)
                        ]
                    ]
                ]
            ]
        ];
    }

    // 屏幕按钮与键位同义：左移/加一/减一/右移、确认、取消（鼠标可点，不抢键盘焦点）。
    TSharedRef<SUniformGridPanel> ControlGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(4.f));
    const TCHAR* ControlLabels[4] = { TEXT("A 左移"), TEXT("W 加一"), TEXT("S 减一"), TEXT("D 右移") };
    for (int32 Index = 0; Index < 4; ++Index)
    {
        ControlGrid->AddSlot(Index, 0)
        [
            SNew(SBox).WidthOverride(68.f).HeightOverride(38.f)
            [
                SNew(SButton).IsFocusable(false)
                    .ButtonColorAndOpacity(FLinearColor(.10f, .15f, .15f, 1.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnControlButton, Index))
                [
                    SNew(STextBlock).Text(FText::FromString(ControlLabels[Index]))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(FSlateColor(Ivory))
                ]
            ]
        ];
    }

    TSharedRef<SHorizontalBox> ActionRow = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
        [
            SNew(SBox).WidthOverride(138.f).HeightOverride(38.f)
            [
                SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(FLinearColor(.16f, .28f, .20f, 1.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnConfirmButton))
                [
                    SNew(STextBlock).Text(FText::FromString(TEXT("确认 (Enter)")))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Ivory))
                ]
            ]
        ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SBox).WidthOverride(138.f).HeightOverride(38.f)
            [
                SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(FLinearColor(.16f, .10f, .08f, 1.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked(FOnClicked::CreateSP(this, &SRuinsPasswordPanel::OnCancelButton))
                [
                    SNew(STextBlock).Text(FText::FromString(TEXT("取消 (Esc)")))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Ivory))
                ]
            ]
        ];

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
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 8.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("拨动滚轮")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Gold))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(SBox).WidthOverride(292.f)[ WheelGrid ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("已找到的线索")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(Gold))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(SBox).WidthOverride(286.f)[ ClueGrid ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 2.f)
                    [
                        SNew(STextBlock)
                            .Text(TAttribute<FText>::CreateSP(this, &SRuinsPasswordPanel::StatusText))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
                            .ColorAndOpacity(TAttribute<FSlateColor>::CreateSP(this, &SRuinsPasswordPanel::StatusColor))
                            .Justification(ETextJustify::Center)
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
                    [
                        ControlGrid
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
                    [
                        ActionRow
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
                    [
                        SNew(STextBlock).Text(FText::FromString(TEXT("W/S 加减   A/D 选位   Enter 确认   Esc 取消")))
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

FText SRuinsPasswordPanel::WheelText(int32 Slot) const
{
    const TCHAR Digit = TCHAR('0' + Wheels.GetDigit(Slot));
    return FText::FromString(Wheels.GetCursor() == Slot
        ? FString::Printf(TEXT("[%c]"), Digit)
        : FString::Printf(TEXT(" %c "), Digit));
}

FSlateColor SRuinsPasswordPanel::WheelBorderColor(int32 Slot) const
{
    const FLinearColor Gold(.83f, .60f, .31f, 1.f);
    const FLinearColor Rim(.29f, .23f, .14f, 1.f);
    return FSlateColor(Wheels.GetCursor() == Slot ? Gold : Rim);
}

FSlateColor SRuinsPasswordPanel::WheelDigitColor(int32 Slot) const
{
    const FLinearColor Gold(.83f, .60f, .31f, 1.f);
    const FLinearColor Ivory(.96f, .91f, .77f, 1.f);
    return FSlateColor(Wheels.GetCursor() == Slot ? Gold : Ivory);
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

FReply SRuinsPasswordPanel::Adjust(int32 Delta)
{
    if (AcceptsInput()) Wheels.Adjust(Delta);
    return FReply::Handled();
}

FReply SRuinsPasswordPanel::MoveCursor(int32 Delta)
{
    if (AcceptsInput()) Wheels.MoveCursor(Delta);
    return FReply::Handled();
}

FReply SRuinsPasswordPanel::Submit()
{
    // 保持面板存活到回调返回：OnSubmit 可能关闭面板并释放最后一个引用。
    const TSharedRef<SRuinsPasswordPanel> KeepAlive = SharedThis(this);
    if (AcceptsInput())
    {
        const FString Code = Wheels.ToCode();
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

FReply SRuinsPasswordPanel::OnControlButton(int32 Action)
{
    switch (Action)
    {
    case 0: return MoveCursor(-1);
    case 1: return Adjust(1);
    case 2: return Adjust(-1);
    case 3: return MoveCursor(1);
    default: return FReply::Handled();
    }
}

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
    if (Key == EKeys::Enter)
    {
        // 只响应首次按下：长按 Enter 不允许重复提交、消耗多次机会。
        if (!InKeyEvent.IsRepeat()) Submit();
        return FReply::Handled();
    }
    // W/S 调当前位、A/D 移光标；方向键等价。长按的 Key repeat 逐次生效（每来一次回调拨一格），
    // 便于快速拨动；跨位移动在边界夹住，不会越界。
    if (Key == EKeys::W || Key == EKeys::Up) return Adjust(1);
    if (Key == EKeys::S || Key == EKeys::Down) return Adjust(-1);
    if (Key == EKeys::A || Key == EKeys::Left) return MoveCursor(-1);
    if (Key == EKeys::D || Key == EKeys::Right) return MoveCursor(1);
    return FReply::Unhandled();
}
