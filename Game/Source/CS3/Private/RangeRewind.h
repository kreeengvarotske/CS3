#pragma once

#include "CoreMinimal.h"
#include "RangeRewind.generated.h"

USTRUCT()
struct FRangePose
{
    GENERATED_BODY()

    UPROPERTY()
    FVector Center = FVector::ZeroVector;
    UPROPERTY()
    double Time = -1;
    UPROPERTY()
    float HalfHeight = 0;
    UPROPERTY()
    float Radius = 0;

    bool Intersect(const FVector& Start, const FVector& End, FVector& HitPoint) const;
};

namespace RangeRewind
{
    constexpr double MaxHistory = 1.0;
    constexpr double Interpolation = 2.0 / 64;
    double SelectTime(double Now, double PingSeconds, double RequestedTime);
    bool Check();
}
