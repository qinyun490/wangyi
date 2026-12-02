// 系统：UI / 职责：战术地图界面（地表/地下切换、测绘贴图、关闭） / 信号：无 / 方法：见文件内类声明 / 依赖：ARuinsMapCharacter, UTexture2D
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

class ARuinsMapCharacter;
class UTexture2D;

namespace RuinsMapProjection
{
    // Both orthographic surveys cover this square in centimetres around world (0,0).
    inline constexpr double WorldSpan = 24000.;
    WANGYI_API FVector2D ToUV(const FVector& World);
    WANGYI_API FVector2D Heading(double YawDegrees);
    WANGYI_API FBox2D VisibleUV(FVector2D PlayerUV, bool bExpanded);
    WANGYI_API bool IsUnderground(double FeetZ, TOptional<bool> Previous = {});
}

class WANGYI_API SRuinsTacticalMap final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRuinsTacticalMap) : _Player(nullptr), _SurfaceMap(nullptr), _UndergroundMap(nullptr), _Expanded(false) {}
        SLATE_ARGUMENT(ARuinsMapCharacter*, Player)
        SLATE_ARGUMENT(UTexture2D*, SurfaceMap)
        SLATE_ARGUMENT(UTexture2D*, UndergroundMap)
        SLATE_ARGUMENT(bool, Expanded)
        SLATE_EVENT(FSimpleDelegate, OnDismiss)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    bool SupportsKeyboardFocus() const override { return bExpanded; }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
    int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;

private:
    enum class EButton : uint8 { None, Surface, Underground, Close };
    EButton ButtonAt(const FGeometry& Geometry, FVector2D ScreenPoint) const;
    void UpdateFloor();
    FSlateBrush SurfaceBrush, UndergroundBrush;
    TWeakObjectPtr<ARuinsMapCharacter> Explorer;
    TOptional<bool> PlayerFloor;
    TOptional<bool> InspectionFloor;
    FSimpleDelegate Dismiss;
    EButton Pressed = EButton::None;
    bool bExpanded = false;
};