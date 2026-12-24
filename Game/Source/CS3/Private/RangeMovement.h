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
    constexpr double WalkSpeed = Speed * 0.52;
    constexpr double JumpImpulse = 301.993377;
    constexpr double Gravity = 800.0;
    constexpr double Spread = 0.0006;
    constexpr double Standing = 0.00641;
    constexpr double Crouched = 0.00481;
    constexpr double Moving = 0.17506;
    constexpr double RangeCm = 8192 * Unit;
    double Inaccuracy(double SpeedUnits, bool bCrouched = false, bool bQuietWalk = false);
    double AirInaccuracy(double VerticalSpeedUnits);
    bool CheckMovement();
}

UCLASS()
class URangeMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    URangeMovement();
    bool bQuietWalk = false;
    double GetStaminaPenalty() const { return StaminaPenalty; }
    int32 GetStepCount() const { return Steps; }
    int32 GetLandingCount() const { return Landings; }
    void ResetStamina() { StaminaPenalty = 0; StepDistance = 0; }
    virtual float GetGravityZ() const override;
    virtual float GetMaxSpeed() const override;
    virtual void UpdateFromCompressedFlags(uint8 Flags) override;
    virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
    virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
    virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;

protected:
    virtual void BeginPlay() override;
    virtual void ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations) override;
    virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

private:
    double StaminaPenalty = 0;
    double StepDistance = 0;
    int32 Steps = 0;
    int32 Landings = 0;
    UPROPERTY()
    TObjectPtr<class USoundBase> Footstep;
};

UCLASS()
class ARangeCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    ARangeCharacter(const FObjectInitializer& Init);
};
