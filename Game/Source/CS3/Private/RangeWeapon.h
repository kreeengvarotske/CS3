#pragma once

#include "CoreMinimal.h"
#include "RangeMagazine.h"
#include "RangeRecoil.h"

struct FRangeShot
{
    FVector LocalDirection = FVector::ForwardVector;
    double Inaccuracy = 0;
    double SpreadOffset = 0;
};

// Simulation state is independent of the controller, camera and world.
class FRangeWeapon
{
public:
    void Initialize(int32 Seed);
    void Reset();
    void Recover(double DeltaSeconds, bool bCrouched);
    bool TickTrigger(double Now, bool bPressed, bool bHeld, bool bReload, bool& bStartedBurst);
    FRangeShot MakeShot(double MovementInaccuracy, bool bApplySpread, bool bApplyKick);

    const FRangeMagazine& GetMagazine() const { return Magazine; }
    double GetShotPenalty() const { return Recoil.Penalty; }

private:
    FRangeMagazine Magazine;
    FRangeRecoil Recoil;
    FRandomStream ShotRandom;
    bool bNewBurstPending = true;
};
