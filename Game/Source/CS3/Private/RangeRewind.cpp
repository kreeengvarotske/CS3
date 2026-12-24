#include "RangeRewind.h"

bool FRangePose::Intersect(const FVector& Start, const FVector& End, FVector& HitPoint) const
{
    if (Radius <= 0) return false;
    const FVector Offset(0, 0, FMath::Max(0.f, HalfHeight - Radius));
    const FVector Bottom = Center - Offset, Top = Center + Offset;
    FVector RayPoint, AxisPoint;
    FMath::SegmentDistToSegmentSafe(Start, End, Bottom, Top, RayPoint, AxisPoint);
    const double RadiusSq = FMath::Square(Radius);
    if (FVector::DistSquared(RayPoint, AxisPoint) > RadiusSq) return false;

    // Find the first contact between the ray origin and the closest point.
    double Low = 0, High = 1;
    for (int32 Step = 0; Step < 20; ++Step)
    {
        const double Mid = (Low + High) * 0.5;
        const FVector Point = FMath::Lerp(Start, RayPoint, Mid);
        const FVector Closest = FMath::ClosestPointOnSegment(Point, Bottom, Top);
        if (FVector::DistSquared(Point, Closest) <= RadiusSq) High = Mid;
        else Low = Mid;
    }
    HitPoint = FMath::Lerp(Start, RayPoint, High);
    return true;
}

double RangeRewind::SelectTime(double Now, double PingSeconds, double RequestedTime)
{
    const double Expected = Now - FMath::Clamp(PingSeconds + Interpolation, 0.0, MaxHistory);
    if (!FMath::IsFinite(RequestedTime) || RequestedTime > Now ||
        RequestedTime < Now - MaxHistory || FMath::Abs(RequestedTime - Expected) > 0.2)
        return Expected;
    return RequestedTime;
}

bool RangeRewind::Check()
{
    FRangePose Pose;
    Pose.Center = FVector(1000, 0, 90);
    Pose.Radius = 34;
    Pose.HalfHeight = 88;
    FVector Point;
    const FVector Start(0, 0, 117), End(2000, 0, 117);
    if (!Pose.Intersect(Start, End, Point) || !FMath::IsNearlyEqual(Point.X, 966.0, 0.01)) return false;
    Pose.Center.Y = 80;
    return !Pose.Intersect(Start, End, Point) &&
        FMath::IsNearlyEqual(SelectTime(10, 0.18, 9.79), 9.79) &&
        FMath::IsNearlyEqual(SelectTime(10, 0.18, 8), 9.78875) &&
        FMath::IsNearlyEqual(SelectTime(10, 4, 11), 9.0);
}
