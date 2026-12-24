#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RangeMovement.generated.h"

namespace RangeRifle
{
    constexpr double Unit = 2.54; // cm per movement unit
    constexpr double Speed = 215.0;
    constexpr double Accurate = Speed * 0.34;
    constexpr double CrouchSpeed = Accurate;
    constexpr double Spread = 0.0006;
    constexpr double Standing = 0.00641;
    constexpr double Crouched = 0.00481;
    constexpr double Moving = 0.17506;
    constexpr double RangeCm = 8192 * Unit;
    double Inaccuracy(double SpeedUnits, bool bCrouched = false);
    bool CheckMovement();
}

UCLASS()
class URangeMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    URangeMovement();
    virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
};

UCLASS()
class ARangeCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    ARangeCharacter(const FObjectInitializer& Init);
};
