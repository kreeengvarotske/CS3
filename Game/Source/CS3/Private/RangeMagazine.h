#pragma once

#include "CoreMinimal.h"

struct FRangeMagazine
{
    static constexpr int32 Capacity = 30;
    static constexpr double CycleSeconds = 0.1;
    static constexpr double ReloadSeconds = 2.43;

    int32 Rounds = Capacity;
    bool IsReloading() const { return ReloadUntil > 0; }

    bool Tick(double Now, bool bPressed, bool bHeld, bool bReload)
    {
        if (IsReloading() && Now >= ReloadUntil)
        {
            Rounds = Capacity;
            ReloadUntil = 0;
        }
        if (bReload && Rounds < Capacity && !IsReloading())
            ReloadUntil = Now + ReloadSeconds;

        const bool bContinueBurst = bHeld && bWasHeld && !bPressed;
        bWasHeld = bHeld;
        if (IsReloading() || Rounds == 0 || (!bPressed && !bHeld) || Now < NextShot)
            return false;

        // Carry over ordinary frame jitter without accumulating shots during a stall.
        const bool bKeepCadence = bContinueBurst && Now - NextShot < CycleSeconds;
        NextShot = (bKeepCadence ? NextShot : Now) + CycleSeconds;
        --Rounds;
        return true;
    }

private:
    double NextShot = 0;
    double ReloadUntil = 0;
    bool bWasHeld = false;
};
