#include "RangeWeapon.h"
#include "RangeMovement.h"

void FRangeWeapon::Initialize(int32 Seed)
{
    Reset();
    ShotRandom.Initialize(Seed);
}

void FRangeWeapon::Reset()
{
    Magazine = {};
    Recoil = {};
    bNewBurstPending = true;
}

void FRangeWeapon::Recover(double DeltaSeconds, bool bCrouched)
{
    Recoil.Recover(DeltaSeconds, bCrouched);
}

bool FRangeWeapon::TickTrigger(double Now, bool bPressed, bool bHeld, bool bReload, bool& bStartedBurst)
{
    bStartedBurst = false;
    if (!bHeld || bPressed) bNewBurstPending = true;
    const bool bFired = Magazine.Tick(Now, bPressed, bHeld, bReload);
    if (bFired)
    {
        bStartedBurst = bNewBurstPending;
        if (bStartedBurst) Recoil.BurstShots = 0;
        bNewBurstPending = false;
    }
    if (Magazine.IsReloading()) bNewBurstPending = true;
    return bFired;
}

FRangeShot FRangeWeapon::MakeShot(double MovementInaccuracy, bool bApplySpread, bool bApplyKick)
{
    const double Radius = MovementInaccuracy + Recoil.Penalty;
    FVector2D Error = FVector2D::ZeroVector;
    if (bApplySpread)
    {
        auto Sample = [&](double SampleRadius)
        {
            const double Angle = ShotRandom.FRand() * 2 * UE_DOUBLE_PI;
            return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (ShotRandom.FRand() * SampleRadius);
        };
        Error = Sample(Radius);
        Error += Sample(RangeRifle::Spread);
    }
    const FRotator Kick = bApplyKick ? Recoil.ShotKick() : FRotator::ZeroRotator;
    Recoil.RegisterShot();
    return {Kick.RotateVector(FVector(1, Error.X, Error.Y).GetSafeNormal()), Radius, Error.Size()};
}
