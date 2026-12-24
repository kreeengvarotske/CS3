#pragma once

#include "CoreMinimal.h"

enum class ERangeGear : uint8 { None, Vest, VestHelmet };

struct FRangeDamage
{
    int32 HealthDamage = 0;
    int32 RemainingHealth = 0;
    int32 RemainingArmor = 0;
    int32 PotentialDamage = 0;
    double DistanceCm = 0;
};

namespace RangeRifle
{
    FRangeDamage ResolveHit(FName Zone, double DistanceCm, int32 Health, int32 Armor, bool bHelmet);
    bool CheckDamage();
}
