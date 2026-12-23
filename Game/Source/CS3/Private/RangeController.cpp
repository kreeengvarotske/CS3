#include "Range.h"
#include "RangeClickProbe.h"
#include "Framework/Application/SlateApplication.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "KeyState.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void ARangeController::BeginPlay()
{
    Super::BeginPlay();
    SetInputMode(FInputModeGameOnly());
    bCheck = FParse::Param(FCommandLine::Get(), TEXT("RangeCheck"));
    if (!bCheck && FParse::Param(FCommandLine::Get(), TEXT("RangeBench")))
        BenchmarkStart = FPlatformTime::Seconds();
    float InitialSensitivity = 0;
    if (!bCheck && FParse::Value(FCommandLine::Get(), TEXT("RangeSensitivity="), InitialSensitivity)
        && FMath::IsFinite(InitialSensitivity))
    {
        Sensitivity = FMath::Clamp(InitialSensitivity, 0.001f, 0.5f);
    }
}

bool ARangeController::InputKey(const FInputKeyEventArgs& Params)
{
    if (Params.Event == IE_Axis)
    {
        if (Params.Key == EKeys::MouseX) PendingX += Params.NumSamples;
        if (Params.Key == EKeys::MouseY) PendingY += Params.NumSamples;
    }
    return Super::InputKey(Params);
}

void ARangeController::FlushPressedKeys()
{
    if (ClickProbe) ClickProbe->Reset();
    PendingX = PendingY = PendingShots = 0;
    Super::FlushPressedKeys();
}

void ARangeController::UpdateRotation(float DeltaTime)
{
    const FRotator Before = GetControlRotation();
    RotationBeforeInput = Before;
    if (PlayerInput)
    {
        CurrentInput.MouseX = PlayerInput->GetRawKeyValue(EKeys::MouseX);
        CurrentInput.MouseY = PlayerInput->GetRawKeyValue(EKeys::MouseY);
        RotationInput.Yaw += CurrentInput.MouseX * Sensitivity;
        RotationInput.Pitch += CurrentInput.MouseY * Sensitivity;
    }
    Super::UpdateRotation(DeltaTime);
    const FRotator Turn = (GetControlRotation() - Before).GetNormalized();
    CurrentInput.YawDelta = Turn.Yaw;
    CurrentInput.PitchDelta = Turn.Pitch;
}

void ARangeController::InjectCheckInput(float DeltaTime)
{
    ++CheckFrame;
    const auto Device = FInputDeviceId::CreateFromInternalId(0);
    auto Key = [&](FKey Button, EInputEvent Event)
    {
        // Deliberately omit the final probe press to exercise unmatched data.
        if (ClickProbe && CheckFrame != 150 && Button == EKeys::LeftMouseButton
            && (Event == IE_Pressed || Event == IE_DoubleClick))
            ClickProbe->Press();
        InputKey(FInputKeyEventArgs(nullptr, Device, Button, Event, FPlatformTime::Cycles64()));
    };
    auto Axis = [&](FKey Button, float Delta)
    {
        if (ClickProbe) ClickProbe->Move(Button == EKeys::MouseX ? Delta : 0, Button == EKeys::MouseY ? Delta : 0);
        InputKey(FInputKeyEventArgs(nullptr, Device, Button, Delta, DeltaTime, 1, FPlatformTime::Cycles64()));
    };
    switch (CheckFrame)
    {
    case 30: Key(EKeys::K, IE_Pressed); break;
    case 150:
        Axis(EKeys::MouseX, 180);
        Key(EKeys::LeftMouseButton, IE_Pressed);
        Key(EKeys::LeftMouseButton, IE_Released);
        Key(EKeys::K, IE_Pressed);
        break;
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
    case 95:
        Axis(EKeys::MouseX, -100);
        Key(EKeys::LeftMouseButton, IE_Pressed);
        Key(EKeys::LeftMouseButton, IE_Released);
        Axis(EKeys::MouseX, -80);
        Key(EKeys::LeftMouseButton, IE_DoubleClick);
        Key(EKeys::LeftMouseButton, IE_Released);
        break;
    case 100: Key(EKeys::W, IE_Pressed); break;
    case 110: Key(EKeys::Right, IE_Pressed); break;
    case 111: Key(EKeys::Right, IE_Released); break;
    case 120: Key(EKeys::Left, IE_Pressed); break;
    case 121: Key(EKeys::Left, IE_Released); break;
    case 130: Key(EKeys::W, IE_Released); break;
    case 161: Key(EKeys::R, IE_Pressed); break;
    case 162: Key(EKeys::R, IE_Released); break;
    case 164: case 173: case 182: Key(EKeys::T, IE_Pressed); break;
    case 165: case 174: case 183: Key(EKeys::T, IE_Released); break;
    case 185: case 188: case 191: case 194: Key(EKeys::F6, IE_Pressed); break;
    case 186: case 189: case 192: case 195: Key(EKeys::F6, IE_Released); break;
    }
    if (CheckFrame >= 112 && CheckFrame < 120) Axis(EKeys::MouseX, -10);
}

void ARangeController::PlayerTick(float DeltaTime)
{
    if (bCheck) InjectCheckInput(DeltaTime);
    if (!bCheck && LastTime == 0 && FParse::Param(FCommandLine::Get(), TEXT("RangeAutoRecord")))
        StartCapture();
    CurrentInput = {};
    CurrentInput.DegreesPerUnit = Sensitivity;
    Super::PlayerTick(DeltaTime);
    CurrentInput.SamplesX = PendingX;
    CurrentInput.SamplesY = PendingY;
    PendingX = PendingY = 0;
    if (PlayerInput && GetCharacter())
    {
        // UE already includes double-click presses in IE_Pressed.
        if (const FKeyState* Button = PlayerInput->GetKeyState(EKeys::LeftMouseButton))
        {
            CurrentInput.Presses = Button->EventCounts[IE_Pressed].Num();
            PendingShots += CurrentInput.Presses;
        }
    }
    static const auto* Cap = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
    static const auto* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
    MaxFPS = Cap->GetFloat();
    AA = Method->GetInt();
    MarkerTime = FMath::Max(0.f, MarkerTime - DeltaTime);
    const double Now = FPlatformTime::Seconds();
    if (LastTime == 0) WindowStart = Now;
    if (LastTime > 0 && Now > LastTime)
    {
        FrameMs = (Now - LastTime) * 1000;
        ++FrameCount;
        const double Elapsed = Now - WindowStart;
        if (Elapsed >= 0.25)
        {
            DisplayFPS = FMath::RoundToInt(FrameCount / Elapsed);
            if (bCheck) UE_LOG(LogTemp, Display, TEXT("RangeFPS %d intervals=%d end=%d"), DisplayFPS, FrameCount, CheckFrame);
            FrameCount = 0;
            WindowStart = Now;
        }
        if (bRecording)
        {
            CurrentInput.Frame = GFrameCounter;
            CurrentInput.FrameMs = FrameMs;
            CurrentInput.MaxFPS = MaxFPS;
            CurrentInput.AA = AA;
            Samples.Add(CurrentInput);
            if (Samples.Num() >= 120000) bStopAfterCamera = true;
        }
    }
    LastTime = Now;
    if (BenchmarkStart > 0)
    {
        if (!bRecording && Now - BenchmarkStart >= 3)
        {
            StartCapture();
            BenchmarkStart = Now;
        }
        else if (bRecording && Now - BenchmarkStart >= 12)
        {
            SaveCapture();
            BenchmarkStart = 0;
            ConsoleCommand(TEXT("Quit"));
        }
        return;
    }
    ACharacter* RangePawn = GetCharacter();
    if (bCheck && CheckFrame == 130 && RangePawn)
        bMoved = RangePawn->GetActorLocation().X > 1;
    if (bCheck && CheckFrame == 160)
    {
        bAimValid &= Shots == 6 && Hits == 4 && HeadHits == 3 && ShotRows.Num() == 7 && Samples.Num() == 120
            && Status == TEXT("SAVED");
        UE_LOG(LogTemp, Display, TEXT("RangeCheck shots=%d hits=%d moved=%d"), Shots, Hits, bMoved);
    }
    if (bCheck && CheckFrame == 180) ConsoleCommand(TEXT("Shot"));
    if (bCheck && (CheckFrame == 186 || CheckFrame == 189 || CheckFrame == 192 || CheckFrame == 195))
    {
        UE_LOG(LogTemp, Display, TEXT("RangeCap %.0f"), MaxFPS);
    }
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
    const int32 Coarse = int(WasInputKeyJustPressed(EKeys::Up)) - int(WasInputKeyJustPressed(EKeys::Down));
    const int32 Fine = int(WasInputKeyJustPressed(EKeys::Right)) - int(WasInputKeyJustPressed(EKeys::Left));
    Sensitivity = FMath::Clamp(Sensitivity + Coarse * 0.005f + Fine * 0.001f, 0.001f, 0.5f);
    if (WasInputKeyJustPressed(EKeys::F6))
    {
        const int32 NextCap = MaxFPS <= 0 ? 60 : MaxFPS < 120 ? 120 : MaxFPS < 240 ? 240 : 0;
        ConsoleCommand(FString::Printf(TEXT("t.MaxFPS %d"), NextCap));
    }
    if (WasInputKeyJustPressed(EKeys::R))
    {
        RangePawn->TeleportTo(FVector(0, 0, 94), FRotator::ZeroRotator);
        RangePawn->GetMovementComponent()->StopMovementImmediately();
        SetControlRotation(FRotator::ZeroRotator);
        Shots = Hits = 0;
        HeadHits = 0;
        TargetPhase = 0;
        MarkerTime = 0;
    }
    const bool bToggleTarget = WasInputKeyJustPressed(EKeys::T);
    if (bToggleTarget) TargetSpeed = (TargetSpeed + 1) % 3;
    if (TargetSpeed || bToggleTarget)
    {
        ARangeMode* Mode = GetWorld()->GetAuthGameMode<ARangeMode>();
        AActor* Target = Mode ? Mode->CenterTarget.Get() : nullptr;
        if (Target)
        {
            if (!TargetSpeed) TargetPhase = 0;
            else if (!WasInputKeyJustPressed(EKeys::R))
                TargetPhase += DeltaTime * (TargetSpeed == 1 ? 1.5 : 3.0);
            const double Offset = 200 * FMath::Sin(TargetPhase);
            Target->SetActorLocation(FVector(1000, Offset, 160));
            if (bCheck && (CheckFrame == 172 || CheckFrame == 180 || CheckFrame == 182))
            {
                bAimValid &= TargetSpeed == (CheckFrame == 172 ? 1 : CheckFrame == 180 ? 2 : 0);
                bAimValid &= TargetSpeed ? Offset != 0 : Offset == 0;
                for (double Height : {160., 115.})
                {
                    FHitResult TestHit;
                    GetWorld()->LineTraceSingleByChannel(TestHit, FVector(900, Offset, Height),
                        FVector(1100, Offset, Height), ECC_Visibility);
                    bAimValid &= TestHit.GetActor() && TestHit.GetActor()->ActorHasTag(Height == 160 ? TEXT("Head") : TEXT("Torso"));
                }
            }
        }
        else if (bCheck) bAimValid = false;
    }
    if (WasInputKeyJustPressed(EKeys::One)) ConsoleCommand(TEXT("r.AntiAliasingMethod 0"));
    if (WasInputKeyJustPressed(EKeys::Two)) ConsoleCommand(TEXT("r.AntiAliasingMethod 1"));
    if (WasInputKeyJustPressed(EKeys::Three)) ConsoleCommand(TEXT("r.AntiAliasingMethod 2"));
    if (WasInputKeyJustPressed(EKeys::K))
    {
        if (bRecording) bStopAfterCamera = true;
        else StartCapture();
    }
}

void ARangeController::UpdateCameraManager(float DeltaSeconds)
{
    Super::UpdateCameraManager(DeltaSeconds);
    if (PlayerCameraManager && GetPawn())
    {
        for (int32 Index = 0; Index < PendingShots; ++Index) Shoot(Index);
    }
    if (ClickProbe) ClickProbe->Reset();
    PendingShots = 0;
    if (bStopAfterCamera) SaveCapture();
}

void ARangeController::Shoot(int32 Index)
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
            || (Shots == 3 && Zone == TEXT("Miss"))
            || ((Shots == 4 || Shots == 5) && Zone == TEXT("Head"))
            || (Shots == 6 && Zone == TEXT("Miss"));
    }
    if (bHit) ++Hits;
    if (Zone == TEXT("Head")) ++HeadHits;
    MarkerTime = bHit ? 0.16f : 0.f;
    if (bRecording)
    {
        const FVector Point = Hit.ImpactPoint;
        FString Row = FString::Printf(TEXT("%d,%llu,%.3f,%.3f,%.3f,%.7f,%.7f,%.7f,%s,%.3f,%.3f,%.3f"),
            Samples.Num(), GFrameCounter, Origin.X, Origin.Y, Origin.Z, Aim.X, Aim.Y, Aim.Z,
            *Zone, Point.X, Point.Y, Point.Z);
        const FRangeClick* Click = ClickProbe ? ClickProbe->Match(Index, PendingShots,
            CurrentInput.MouseX, CurrentInput.MouseY) : nullptr;
        if (Click && Samples.Num() > 0 && !WasInputKeyJustPressed(EKeys::R))
        {
            if (!bCheck && ShotRows.Num() == 1)
                UE_LOG(LogTemp, Display, TEXT("Range: first shot matched Slate input"));
            FRotator AtPress = RotationBeforeInput;
            AtPress.Yaw += Click->Delta.X * CurrentInput.DegreesPerUnit;
            AtPress.Pitch = FMath::Clamp(FRotator::NormalizeAxis(AtPress.Pitch) +
                Click->Delta.Y * CurrentInput.DegreesPerUnit, double(PlayerCameraManager->ViewPitchMin),
                double(PlayerCameraManager->ViewPitchMax));
            FHitResult ProbeHit;
            GetWorld()->LineTraceSingleByChannel(ProbeHit, Origin, Origin + AtPress.Vector() * 10000,
                ECC_Visibility, Params);
            const AActor* ProbeTarget = ProbeHit.GetActor();
            const FString ProbeZone = ProbeTarget && ProbeTarget->ActorHasTag(TEXT("Dummy"))
                ? ProbeTarget->Tags.Last().ToString() : TEXT("Miss");
            Row += FString::Printf(TEXT(",%s,%.6f,%.6f,%.6f,%s"), bCheck ? TEXT("Synthetic") : TEXT("Slate"),
                Click->TimeMs, FRotator::NormalizeAxis(AtPress.Yaw), AtPress.Pitch, *ProbeZone);
        }
        else
        {
            Row += ClickProbe ? TEXT(",Unmatched,,,,") : TEXT(",Off,,,,");
        }
        ShotRows.Add(MoveTemp(Row));
    }
}

void ARangeController::StartCapture()
{
    Samples.Reset();
    ShotRows.Reset();
    ShotRows.Add(TEXT("Sample,Frame,X,Y,Z,AimX,AimY,AimZ,Zone,ImpactX,ImpactY,ImpactZ,Probe,PressMs,PressYaw,PressPitch,PressZone"));
    if (bCheck)
    {
        ClickProbe = MakeShared<FRangeClickProbe>(nullptr);
    }
    else if (IsLocalController() && FSlateApplication::IsInitialized() && FParse::Param(FCommandLine::Get(), TEXT("ClickProbe")))
    {
        ClickProbe = MakeShared<FRangeClickProbe>(GetWorld()->GetGameViewport());
        if (!FSlateApplication::Get().RegisterInputPreProcessor(ClickProbe)) ClickProbe.Reset();
    }
    bRecording = true;
    UE_LOG(LogTemp, Display, TEXT("Range capture started, probe=%s"),
        bCheck ? TEXT("Synthetic") : ClickProbe ? TEXT("Slate") : TEXT("Off"));
    Status = TEXT("REC");
}

void ARangeController::SaveCapture()
{
    if (ClickProbe && !bCheck && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(ClickProbe);
    ClickProbe.Reset();
    bRecording = false;
    bStopAfterCamera = false;
    const FString Folder = FPaths::ProjectSavedDir() / TEXT("Measurements");
    const FString Base = Folder / FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-%s"));
    FString Frames(TEXT("FrameTimeMs,Frame,MouseX,MouseY,DegreesPerUnit,YawDelta,PitchDelta,MaxFPS,AA,SamplesX,SamplesY,Presses\n"));
    Frames.Reserve(80 * Samples.Num());
    for (const FRangeInputSample& Sample : Samples)
    {
        Frames += FString::Printf(TEXT("%.6f,%llu,%.6f,%.6f,%.8f,%.8f,%.8f,%.2f,%d,%d,%d,%d\n"),
            Sample.FrameMs, Sample.Frame, Sample.MouseX, Sample.MouseY, Sample.DegreesPerUnit,
            Sample.YawDelta, Sample.PitchDelta, Sample.MaxFPS, Sample.AA,
            Sample.SamplesX, Sample.SamplesY, Sample.Presses);
    }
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
