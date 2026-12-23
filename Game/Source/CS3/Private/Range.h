#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Range.generated.h"

struct FRangeInputSample
{
    uint64 Frame = 0;
    float FrameMs = 0;
    float MouseX = 0;
    float MouseY = 0;
    float DegreesPerUnit = 0;
    double YawDelta = 0;
    double PitchDelta = 0;
    float MaxFPS = 0;
    int32 AA = 0;
};

UCLASS()
class ARangeMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARangeMode();
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void InitGame(const FString& Map, const FString& Options, FString& Error) override;
};

UCLASS()
class ARangeController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void UpdateRotation(float DeltaTime) override;
    virtual void UpdateCameraManager(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    int32 Shots = 0;
    int32 Hits = 0;
    float MarkerTime = 0;
    float Sensitivity = 0.05f;
    bool bRecording = false;
    FString Status;
    float FrameMs = 0;
    float MaxFPS = 0;
    int32 AA = 0;

private:
    void Shoot();
    void InjectCheckInput(float DeltaTime);
    void StartCapture();
    void SaveCapture();
    bool bFire = false;
    bool bCheck = false;
    int32 CheckFrame = 0;
    bool bMoved = false;
    bool bAimValid = true;
    double LastTime = 0;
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
