#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class UGameViewportClient;

struct FRangeClick
{
    FVector2D Delta;
    double TimeMs;
};

// Only retain cumulative deltas at button-down, never desktop coordinates.
class FRangeClickProbe final : public IInputProcessor
{
public:
    explicit FRangeClickProbe(UGameViewportClient* InViewport);
    virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
    virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override;
    virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override;

    void Move(double X, double Y);
    void Press();
    void Reset();
    const FRangeClick* Match(int32 Index, int32 Count, float X, float Y) const;

private:
    bool IsCaptured() const;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    const double StartTime = FPlatformTime::Seconds();
    FVector2D Delta = FVector2D::ZeroVector;
    TArray<FRangeClick, TInlineAllocator<4>> Clicks;
};
