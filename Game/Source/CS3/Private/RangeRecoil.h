#pragma once

#include "CoreMinimal.h"

struct FRangeRecoil
{
    static constexpr double FirePenalty = 0.0078;
    static constexpr double InitialRecovery = 0.368;
    static constexpr double FinalRecovery = 0.506;

    double Penalty = 0;
    int32 BurstShots = 0;

    double RecoverySeconds(bool bCrouched = false) const
    {
        const double Blend = FMath::Clamp((BurstShots - 2) / 3.0, 0.0, 1.0);
        return bCrouched ? FMath::Lerp(0.305257, 0.419728, Blend) :
            FMath::Lerp(InitialRecovery, FinalRecovery, Blend);
    }

    void Recover(double DeltaSeconds, bool bCrouched = false)
    {
        Penalty *= FMath::Pow(0.1, DeltaSeconds / RecoverySeconds(bCrouched));
        if (Penalty < 0.000001) Penalty = 0;
    }

    void RegisterShot()
    {
        Penalty += FirePenalty;
        BurstShots = FMath::Min(BurstShots + 1, 30);
    }

    // Original angular offset for consecutive shots on the range.
    FRotator ShotKick() const
    {
        if (BurstShots == 0) return FRotator::ZeroRotator;
        const double Strength = FMath::Min(Penalty / FirePenalty, 3.);
        return FRotator(Strength * 0.6, Strength * 0.3 * FMath::Sin(BurstShots * 0.7), 0);
    }
};
