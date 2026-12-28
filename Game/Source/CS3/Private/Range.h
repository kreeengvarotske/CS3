#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RangeWeapon.h"
#include "RangeDamage.h"
#include "Range.generated.h"

struct FRangeInputSample
{
    uint64 Frame = 0;
    float FrameMs = 0;
    float MouseX = 0;
    float MouseY = 0;
    int32 SamplesX = 0;
    int32 SamplesY = 0;
    int32 Presses = 0;
    float DegreesPerUnit = 0;
    double YawDelta = 0;
    double PitchDelta = 0;
    float MaxFPS = 0;
    int32 AA = 0;
};

struct FRangeDummy
{
    TArray<TWeakObjectPtr<AActor>> Parts;
    int32 Health = 100;
    int32 Armor = 0;
    float RespawnTime = 0;
    void SetActive(bool bActive, ERangeGear Gear);
};

UCLASS()
class ARangeMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARangeMode();
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void InitGame(const FString& Map, const FString& Options, FString& Error) override;
    TWeakObjectPtr<AActor> CenterTarget;
    FRangeDamage HitDummy(const FHitResult& Hit);
    ERangeGear Gear = ERangeGear::None;
    void UpdateDummies(float DeltaTime);
    void ResetDummies();
    bool CheckDummies();
    bool CheckDistanceLane() const;
private:
    TArray<FRangeDummy> Dummies;
    UPROPERTY()
    TObjectPtr<class UStaticMesh> Cube;
    UPROPERTY()
    TObjectPtr<class UStaticMesh> Ball;
    UPROPERTY()
    TObjectPtr<class UMaterial> Base;
    UPROPERTY()
    TObjectPtr<class UMaterial> FlatMaterial;
};

UCLASS()
class ARangeController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void FlushPressedKeys() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void UpdateRotation(float DeltaTime) override;
    virtual void UpdateCameraManager(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    int32 Shots = 0;
    int32 Hits = 0;
    int32 HeadHits = 0;
    int32 BurstHits = 0;
    int32 BurstDamage = 0;
    int32 Eliminations = 0;
    FRangeDamage LastHit;
    ERangeGear TargetGear = ERangeGear::None;
    int32 BurstShots = 0;
    FString LastZone;
    uint32 HitMask = 0;
    uint32 HeadMask = 0;
    double SpeedUnits = 0;
    bool bCrouched = false;
    bool bQuietWalk = false;
    bool bInAir = false;
    double AirPenalty = 0;
    double StaminaPenalty = 0;
    int32 TargetSpeed = 0;
    int32 FiringStation = 1;
    double TargetPhase = 0;
    float MarkerTime = 0;
    float Sensitivity = 0.05f;
    bool bRecording = false;
    FString Status;
    float FrameMs = 0;
    int32 DisplayFPS = 0;
    float MaxFPS = 0;
    int32 AA = 0;

    const FRangeMagazine& GetMagazine() const { return Weapon.GetMagazine(); }
    double GetShotPenalty() const { return Weapon.GetShotPenalty(); }

private:
    void Shoot(int32 Index);
    TSharedPtr<class FRangeClickProbe> ClickProbe;
    TSharedPtr<class FRangeInputTimeline> InputTimeline;
    FRotator RotationBeforeInput;
    void InjectCheckInput(float DeltaTime);
    void StartCapture();
    void SaveCapture();
    int32 PendingShots = 0;
    FRangeWeapon Weapon;
    bool bWaitForTriggerRelease = false;
    int32 PendingX = 0;
    int32 PendingY = 0;
    bool bStopAfterCamera = false;
    bool bCheck = false;
    double BenchmarkStart = 0;
    double BenchmarkGameMs = 0;
    double BenchmarkRenderMs = 0;
    double BenchmarkGpuMs = 0;
    int32 BenchmarkCpuSamples = 0;
    int32 BenchmarkGpuSamples = 0;
    int32 CheckFrame = 0;
    int32 StrafeStage = 0;
    int32 StepsBeforeWalk = 0;
    double WalkStartX = 0;
    double BurstTestStart = 0;
    double JumpCheckStartZ = 0;
    double JumpCheckApex = 0;
    double JumpCheckLandedAt = 0;
    double FirstJumpApex = 0;
    bool bMoved = false;
    bool bAimValid = true;
    double LastTime = 0;
    double LastWeaponTick = -1;
    double WindowStart = 0;
    int32 FrameCount = 0;
    FRangeInputSample CurrentInput;
    TArray<FRangeInputSample> Samples;
    TArray<FString> ShotRows;
};

UCLASS()
class ARangeHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
