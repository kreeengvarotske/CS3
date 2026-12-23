#include "Range.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void ARangeController::BeginPlay()
{
    Super::BeginPlay();
    SetInputMode(FInputModeGameOnly());
    bCheck = FParse::Param(FCommandLine::Get(), TEXT("RangeCheck"));
}

void ARangeController::UpdateRotation(float DeltaTime)
{
    if (PlayerInput)
    {
        RotationInput.Yaw += PlayerInput->GetRawKeyValue(EKeys::MouseX) * Sensitivity;
        RotationInput.Pitch += PlayerInput->GetRawKeyValue(EKeys::MouseY) * Sensitivity;
    }
    Super::UpdateRotation(DeltaTime);
}

void ARangeController::InjectCheckInput(float DeltaTime)
{
    ++CheckFrame;
    const auto Device = FInputDeviceId::CreateFromInternalId(0);
    auto Key = [&](FKey Button, EInputEvent Event)
    {
        InputKey(FInputKeyEventArgs(nullptr, Device, Button, Event, FPlatformTime::Cycles64()));
    };
    auto Axis = [&](FKey Button, float Delta)
    {
        InputKey(FInputKeyEventArgs(nullptr, Device, Button, Delta, DeltaTime, 1, FPlatformTime::Cycles64()));
    };
    switch (CheckFrame)
    {
    case 30: case 150: Key(EKeys::K, IE_Pressed); break;
    case 31: case 151: Key(EKeys::K, IE_Released); break;
    case 50: Key(EKeys::LeftMouseButton, IE_Pressed); break;
    case 51: case 71: case 91: Key(EKeys::LeftMouseButton, IE_Released); break;
    case 70:
        Axis(EKeys::MouseY, -44);
        Key(EKeys::LeftMouseButton, IE_Pressed);
        break;
    case 90:
        Axis(EKeys::MouseY, 44);
        Axis(EKeys::MouseX, 180);
        Key(EKeys::LeftMouseButton, IE_Pressed);
        break;
    case 100: Key(EKeys::W, IE_Pressed); break;
    case 130: Key(EKeys::W, IE_Released); break;
    case 161: Key(EKeys::R, IE_Pressed); break;
    case 162: Key(EKeys::R, IE_Released); break;
    }
}

void ARangeController::PlayerTick(float DeltaTime)
{
    if (bCheck) InjectCheckInput(DeltaTime);
    Super::PlayerTick(DeltaTime);
    MarkerTime = FMath::Max(0.f, MarkerTime - DeltaTime);
    const double Now = FPlatformTime::Seconds();
    if (LastTime > 0 && Now > LastTime)
    {
        FrameMs = (Now - LastTime) * 1000;
        if (bRecording)
        {
            Samples.Add(FrameMs);
            if (Samples.Num() >= 120000) SaveCapture();
        }
    }
    LastTime = Now;
    ACharacter* RangePawn = GetCharacter();
    if (bCheck && CheckFrame == 130 && RangePawn)
        bMoved = RangePawn->GetActorLocation().X > 1;
    if (bCheck && CheckFrame == 160)
    {
        bAimValid &= Shots == 3 && Hits == 2 && ShotRows.Num() == 4 && Samples.Num() == 120
            && Status == TEXT("SAVED");
        UE_LOG(LogTemp, Display, TEXT("RangeCheck shots=%d hits=%d moved=%d"), Shots, Hits, bMoved);
    }
    if (bCheck && CheckFrame == 180) ConsoleCommand(TEXT("Shot"));
    if (bCheck && CheckFrame == 200)
    {
        const bool bPassed = bAimValid && bMoved && Shots == 0 && RangePawn
            && RangePawn->GetActorLocation().Size2D() < 1 && GetControlRotation().IsNearlyZero();
        UE_LOG(LogTemp, Display, TEXT("RangeCheck %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"));
        ConsoleCommand(TEXT("Quit"));
        return;
    }
    if (!RangePawn) return;

    const FRotator Heading(0, GetControlRotation().Yaw, 0);
    RangePawn->AddMovementInput(Heading.Vector(), int(IsInputKeyDown(EKeys::W)) - int(IsInputKeyDown(EKeys::S)));
    RangePawn->AddMovementInput(Heading.RotateVector(FVector::RightVector),
        int(IsInputKeyDown(EKeys::D)) - int(IsInputKeyDown(EKeys::A)));
    if (WasInputKeyJustPressed(EKeys::LeftMouseButton)) bFire = true;
    if (WasInputKeyJustPressed(EKeys::Up)) Sensitivity = FMath::Min(0.5f, Sensitivity + 0.005f);
    if (WasInputKeyJustPressed(EKeys::Down)) Sensitivity = FMath::Max(0.005f, Sensitivity - 0.005f);
    if (WasInputKeyJustPressed(EKeys::R))
    {
        RangePawn->TeleportTo(FVector(0, 0, 94), FRotator::ZeroRotator);
        RangePawn->GetMovementComponent()->StopMovementImmediately();
        SetControlRotation(FRotator::ZeroRotator);
        Shots = Hits = 0;
        MarkerTime = 0;
    }
    if (WasInputKeyJustPressed(EKeys::One)) ConsoleCommand(TEXT("r.AntiAliasingMethod 0"));
    if (WasInputKeyJustPressed(EKeys::Two)) ConsoleCommand(TEXT("r.AntiAliasingMethod 1"));
    if (WasInputKeyJustPressed(EKeys::Three)) ConsoleCommand(TEXT("r.AntiAliasingMethod 2"));
    if (WasInputKeyJustPressed(EKeys::K))
    {
        if (bRecording) SaveCapture();
        else StartCapture();
    }
}

void ARangeController::UpdateCameraManager(float DeltaSeconds)
{
    Super::UpdateCameraManager(DeltaSeconds);
    if (bFire && PlayerCameraManager && GetPawn())
    {
        bFire = false;
        Shoot();
    }
}

void ARangeController::Shoot()
{
    const FVector Origin = PlayerCameraManager->GetCameraLocation();
    const FVector Aim = PlayerCameraManager->GetCameraRotation().Vector();
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RangeShot), true, GetPawn());
    GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Aim * 10000, ECC_Visibility, Params);
    AActor* Target = Hit.GetActor();
    const bool bHit = Target && Target->ActorHasTag(TEXT("Dummy"));
    const FString Zone = bHit ? Target->Tags.Last().ToString() : TEXT("Miss");
    ++Shots;
    if (bCheck)
    {
        bAimValid &= (Shots == 1 && Zone == TEXT("Head"))
            || (Shots == 2 && Zone == TEXT("Torso"))
            || (Shots == 3 && Zone == TEXT("Miss"));
    }
    if (bHit) ++Hits;
    MarkerTime = bHit ? 0.16f : 0.f;
    if (bRecording)
    {
        const FVector Point = Hit.ImpactPoint;
        ShotRows.Add(FString::Printf(TEXT("%d,%llu,%.3f,%.3f,%.3f,%.7f,%.7f,%.7f,%s,%.3f,%.3f,%.3f"),
            Samples.Num(), GFrameCounter, Origin.X, Origin.Y, Origin.Z, Aim.X, Aim.Y, Aim.Z,
            *Zone, Point.X, Point.Y, Point.Z));
    }
}

void ARangeController::StartCapture()
{
    Samples.Reset();
    ShotRows.Reset();
    ShotRows.Add(TEXT("Sample,Frame,X,Y,Z,AimX,AimY,AimZ,Zone,ImpactX,ImpactY,ImpactZ"));
    bRecording = true;
    Status = TEXT("REC");
}

void ARangeController::SaveCapture()
{
    bRecording = false;
    const FString Folder = FPaths::ProjectSavedDir() / TEXT("Measurements");
    const FString Base = Folder / FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-%s"));
    FString Frames(TEXT("FrameTimeMs\n"));
    for (double Ms : Samples) Frames += FString::Printf(TEXT("%.6f\n"), Ms);
    const bool bSaved = IFileManager::Get().MakeDirectory(*Folder, true)
        && FFileHelper::SaveStringToFile(Frames, *(Base + TEXT("-frames.csv")))
        && FFileHelper::SaveStringArrayToFile(ShotRows, *(Base + TEXT("-shots.csv")));
    Status = bSaved ? TEXT("SAVED") : TEXT("WRITE ERROR");
    UE_LOG(LogTemp, Display, TEXT("Capture %s: %d samples %s"), *Status, Samples.Num(), *Base);
}

void ARangeController::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bRecording) SaveCapture();
    Super::EndPlay(Reason);
}
