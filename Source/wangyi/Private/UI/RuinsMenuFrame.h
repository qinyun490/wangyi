#pragma once

#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"

// Share the entry transition and viewport margins while each designer asset owns its layout.
class SRuinsMenuFrame : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SRuinsMenuFrame) : _DesignSize(1120, 630), _BackdropOpacity(.10f) {}
        SLATE_ARGUMENT(FVector2D, DesignSize)
        SLATE_ARGUMENT(float, BackdropOpacity)
        SLATE_DEFAULT_SLOT(FArguments, Content)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        ChildSlot
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.009f,.017f,.019f,Args._BackdropOpacity))
            .Padding(FMargin(16,12))
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                [
                    SAssignNew(Sheet,SBox)
                    .WidthOverride(Args._DesignSize.X).HeightOverride(Args._DesignSize.Y)
                    [ Args._Content.Widget ]
                ]
            ]
        ];
        SetCanTick(false);
        Sheet->SetRenderOpacity(.22f);
        RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateSP(this,&SRuinsMenuFrame::Reveal));
    }
private:
    EActiveTimerReturnType Reveal(double, float Delta)
    {
        Elapsed += Delta;
        const float Remaining = FMath::Square(1.f - FMath::Clamp(Elapsed / .16f, 0.f, 1.f));
        Sheet->SetRenderOpacity(1.f - .78f * Remaining);
        Sheet->SetRenderTransform(FSlateRenderTransform(FVector2f(0.f, 7.f * Remaining)));
        return Remaining > 0.f ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
    }
    float Elapsed = 0.f;
    TSharedPtr<SBox> Sheet;
};
