#include "RangeClickProbe.h"
#include "Engine/GameViewportClient.h"
#include "Input/Events.h"
#include "UnrealClient.h"

FRangeClickProbe::FRangeClickProbe(UGameViewportClient* InViewport) : Viewport(InViewport) {}

bool FRangeClickProbe::IsCaptured() const
{
    const auto* Client = Viewport.Get();
    return Client && Client->Viewport && Client->Viewport->HasFocus() && Client->Viewport->HasMouseCapture();
}

bool FRangeClickProbe::HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event)
{
    if (!Event.IsTouchEvent() && IsCaptured())
    {
        const FVector2D Movement = Event.GetCursorDelta();
        Move(Movement.X, -Movement.Y);
    }
    return false;
}

bool FRangeClickProbe::HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event)
{
    // With capture, Slate routes double-clicks through button-down as well.
    if (!Event.IsTouchEvent() && Event.GetEffectingButton() == EKeys::LeftMouseButton && IsCaptured())
        Press();
    return false;
}

void FRangeClickProbe::Move(double X, double Y)
{
    Delta += FVector2D(X, Y);
}

void FRangeClickProbe::Press()
{
    Clicks.Add({Delta, (FPlatformTime::Seconds() - StartTime) * 1000.0});
}

void FRangeClickProbe::Reset()
{
    Delta = FVector2D::ZeroVector;
    Clicks.Reset();
}

const FRangeClick* FRangeClickProbe::Match(int32 Index, int32 Count, float X, float Y) const
{
    if (Clicks.Num() != Count || !Clicks.IsValidIndex(Index) || !Delta.Equals(FVector2D(X, Y), 0.0001))
        return nullptr;
    return &Clicks[Index];
}
