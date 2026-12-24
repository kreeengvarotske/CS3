#include "RangeDamage.h"
#include "RangeMovement.h"

FRangeDamage RangeRifle::ResolveHit(FName Zone, double DistanceCm, int32 Health, int32 Armor, bool bHelmet)
{
    constexpr double BaseDamage = 36;
    constexpr double RangeModifier = 0.98;
    constexpr double ArmorRatio = 1.55 * 0.5;
    constexpr double ArmorCost = 0.5;
    double Multiplier = 1.0;
    if (Zone == TEXT("Head")) Multiplier = 4;
    else if (Zone == TEXT("Hip")) Multiplier = 1.25;
    else if (Zone == TEXT("Leg")) Multiplier = 0.75;

    const double Damage = BaseDamage * Multiplier * FMath::Pow(RangeModifier, DistanceCm / (500 * Unit));
    const bool bProtected = Armor > 0 && Zone != TEXT("Leg") && (Zone != TEXT("Head") || bHelmet);
    const double Absorbed = bProtected ? FMath::Min(Damage * (1 - ArmorRatio), Armor / ArmorCost) : 0;
    // Keep fractional damage until the final health and armor updates.
    const int32 Potential = FMath::FloorToInt32(Damage - Absorbed);
    const int32 Applied = FMath::Min(Health, Potential);
    return {Applied, Health - Applied, FMath::Max(0, FMath::FloorToInt32(Armor - Absorbed * ArmorCost)),
        Potential, DistanceCm};
}

bool RangeRifle::CheckDamage()
{
    const auto Near = ResolveHit(TEXT("Torso"), 0, 100, 100, false);
    const auto Far = ResolveHit(TEXT("Torso"), 1500 * Unit, 100, 100, false);
    const auto Bare = ResolveHit(TEXT("Torso"), 1500 * Unit, 100, 0, false);
    const auto Head = ResolveHit(TEXT("Head"), 0, 100, 100, false);
    const auto Helmet = ResolveHit(TEXT("Head"), 0, 100, 100, true);
    const auto Leg = ResolveHit(TEXT("Leg"), 0, 100, 100, true);
    const auto Low = ResolveHit(TEXT("Arm"), 0, 100, 1, true);
    const auto Hip = ResolveHit(TEXT("Hip"), 500 * Unit, 100, 100, false);
    return Near.HealthDamage == 27 && Near.RemainingArmor == 95 && Far.HealthDamage == 26 &&
        Bare.HealthDamage == 33 && Head.PotentialDamage == 144 && Head.RemainingArmor == 100 &&
        Helmet.PotentialDamage == 111 && Helmet.HealthDamage == 100 && Helmet.RemainingArmor == 83 &&
        Leg.HealthDamage == 27 && Leg.RemainingArmor == 100 && Low.HealthDamage == 34 &&
        Low.RemainingArmor == 0 && Hip.HealthDamage == 34;
}
