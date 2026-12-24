#include "RangeMovement.h"

namespace RangeRifle
{
    constexpr double GroundFriction = 5.2;
    constexpr double StopSpeed = 80;
    constexpr double Accelerate = 5.5;
    constexpr double AirAccelerate = 12.0;
    constexpr double AirWishLimit = 30.0;

    // Work in movement units. Opposite input fights the remaining velocity;
    // releasing both keys only applies ground friction.
    static FVector Advance(FVector V, FVector Wish, double Seconds, double MaxSpeed = Speed)
    {
        while (Seconds > 0)
        {
            const double Dt = FMath::Min(Seconds, 1.0 / 128);
            Seconds -= Dt;
            const double Length = V.Size2D();
            if (Length > 0)
            {
                const double Drop = FMath::Max(Length, StopSpeed) * GroundFriction * Dt;
                V *= FMath::Max(0., 1. - Drop / Length);
            }
            const double Room = FMath::Max(0., MaxSpeed - FVector::DotProduct(V, Wish));
            V += Wish * FMath::Min(Room, Accelerate * Speed * Dt);
            V = V.GetClampedToMaxSize2D(FMath::Max(MaxSpeed, Length - FMath::Max(Length, StopSpeed) * GroundFriction * Dt));
        }
        return V;
    }

    double Inaccuracy(double SpeedUnits, bool bCrouched, bool bQuietWalk)
    {
        const double Baseline = bCrouched ? Crouched : Standing;
        if (SpeedUnits <= Accurate + UE_KINDA_SMALL_NUMBER) return Baseline;
        const double Scale = FMath::Min((SpeedUnits - Accurate) / (0.95 * Speed - Accurate), 1.);
        return Baseline + Moving * (bQuietWalk && !bCrouched ? Scale : FMath::Sqrt(FMath::Sqrt(Scale)));
    }

    double AirInaccuracy(double VerticalSpeedUnits)
    {
        const double Scale = FMath::GetMappedRangeValueClamped(
            FVector2D(FMath::Sqrt(JumpImpulse) * 0.25, FMath::Sqrt(JumpImpulse)),
            FVector2D(0.0, 1.0), FMath::Sqrt(FMath::Abs(VerticalSpeedUnits)));
        return 0.10094 * Scale;
    }

    bool CheckMovement()
    {
        const FVector Right = FVector::RightVector;
        const FVector Diagonal = (Right + FVector::ForwardVector).GetSafeNormal();
        for (int32 Hz : {60, 128, 240, 400})
        {
            FVector Run = FVector::ZeroVector, Diag = Run;
            for (int32 I = 0; I < Hz; ++I)
            {
                Run = Advance(Run, Right, 1. / Hz);
                Diag = Advance(Diag, Diagonal, 1. / Hz);
            }
            if (!Run.Equals(Right * Speed, 0.001) || !Diag.Equals(Diagonal * Speed, 0.001)) return false;
            FVector Release = Run, Counter = Run;
            for (int32 I = 0; I < FMath::RoundToInt(0.1 * Hz); ++I)
            {
                Release = Advance(Release, FVector::ZeroVector, 1. / Hz);
                Counter = Advance(Counter, -Right, 1. / Hz);
            }
            if (Release.Y <= Accurate || Counter.Size2D() > Accurate ||
                Advance(Counter, -Right, 0.2).Y >= 0 || !Advance(Release, FVector::ZeroVector, 0.5).IsNearlyZero())
                return false;
        }
        const FVector CrouchWalk = Advance(FVector::ZeroVector, Right, 1., CrouchSpeed);
        const FVector QuietWalk = Advance(FVector::ZeroVector, Diagonal, 1., WalkSpeed);
        return CrouchWalk.Equals(Right * CrouchSpeed, 0.001) && Inaccuracy(CrouchSpeed, true) == Crouched &&
            QuietWalk.Equals(Diagonal * WalkSpeed, 0.001) && Inaccuracy(WalkSpeed, false, true) < Inaccuracy(WalkSpeed) &&
            AirInaccuracy(0) == 0 && FMath::IsNearlyEqual(AirInaccuracy(JumpImpulse), 0.10094) &&
            Inaccuracy(Accurate) == Standing && Inaccuracy(0.95 * Speed) == Standing + Moving;
    }
}

ARangeCharacter::ARangeCharacter(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<URangeMovement>(ACharacter::CharacterMovementComponentName))
{
}

URangeMovement::URangeMovement()
{
    MaxWalkSpeed = static_cast<float>(RangeRifle::Speed * RangeRifle::Unit);
    MaxWalkSpeedCrouched = static_cast<float>(RangeRifle::CrouchSpeed * RangeRifle::Unit);
    GetNavAgentPropertiesRef().bCanCrouch = true;
    JumpZVelocity = static_cast<float>(RangeRifle::JumpImpulse * RangeRifle::Unit);
    AirControl = 1.0f;
    AirControlBoostMultiplier = 0.0f;
}

float URangeMovement::GetGravityZ() const
{
    return static_cast<float>(-RangeRifle::Gravity * RangeRifle::Unit);
}

float URangeMovement::GetMaxSpeed() const
{
    if (IsMovingOnGround() && bQuietWalk && !IsCrouching())
        return static_cast<float>(RangeRifle::WalkSpeed * RangeRifle::Unit);
    return Super::GetMaxSpeed();
}

void URangeMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
    if (bFluid || HasAnimRootMotion() || (!IsMovingOnGround() && !IsFalling()))
    {
        Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
        return;
    }
    if (IsFalling())
    {
        const FVector Wish = Acceleration.GetSafeNormal2D();
        const double Room = FMath::Max(0.0, RangeRifle::AirWishLimit * RangeRifle::Unit - FVector::DotProduct(Velocity, Wish));
        const double Gain = RangeRifle::AirAccelerate * RangeRifle::Speed * RangeRifle::Unit * DeltaTime;
        Velocity += Wish * FMath::Min(Room, Gain);
        return;
    }
    const FVector Planar(Velocity.X, Velocity.Y, 0);
    const double MaxSpeed = IsCrouching() ? RangeRifle::CrouchSpeed :
        bQuietWalk ? RangeRifle::WalkSpeed : RangeRifle::Speed;
    Velocity = RangeRifle::Advance(Planar / RangeRifle::Unit, Acceleration.GetSafeNormal2D(),
        DeltaTime, MaxSpeed) * RangeRifle::Unit;
}
