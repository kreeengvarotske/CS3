#include "Range.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "RangeMovement.h"
#include "RangeClickProbe.h"
#include "RangeInputTimeline.h"
#include "Framework/Application/SlateApplication.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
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

static bool CheckMagazine()
{
    for (const int32 FPS : {60, 137, 400})
    {
        FRangeMagazine Magazine;
        for (int32 Frame = 0; Frame < 3 * FPS; ++Frame)
        {
            const double T = double(Frame) / FPS;
            const bool bShot = Magazine.Tick(T, Frame == 0, true, false);
            if (bShot && FMath::Abs(T - (29 - Magazine.Rounds) * FRangeMagazine::CycleSeconds) > 1.01 / FPS)
                return false;
        }
        if (Magazine.Rounds != 0 || Magazine.Tick(3, true, true, false)) return false;
        if (Magazine.Tick(4, false, false, true) || !Magazine.IsReloading()) return false;
        if (Magazine.Tick(4 + FRangeMagazine::ReloadSeconds - 0.01, true, true, true)) return false;
        if (Magazine.Tick(4 + FRangeMagazine::ReloadSeconds, false, false, false) || Magazine.IsReloading() ||
            Magazine.Rounds != FRangeMagazine::Capacity)
            return false;
        if (!Magazine.Tick(7, true, false, false) || Magazine.Tick(7.05, true, false, false) ||
            Magazine.Tick(8, false, false, false))
            return false;
    }
    return true;
}

void ARangeController::BeginPlay()
{
    Super::BeginPlay();
    SetInputMode(FInputModeGameOnly());
    bCheck = FParse::Param(FCommandLine::Get(), TEXT("RangeCheck"));
    Weapon.Initialize(bCheck ? 42 : FMath::Rand());
    if (bCheck)
    {
        bAimValid = RangeRifle::CheckMovement();
        UE_LOG(LogTemp, Display, TEXT("Ground movement check %s"), bAimValid ? TEXT("PASS") : TEXT("FAIL"));
        const bool bMagazineValid = CheckMagazine();
        UE_LOG(LogTemp, Display, TEXT("Magazine check %s"), bMagazineValid ? TEXT("PASS") : TEXT("FAIL"));
        bAimValid &= bMagazineValid;
        FRangeRecoil Tap, Burst;
        Tap.RegisterShot();
        for (int32 Shot = 0; Shot < 5; ++Shot) Burst.RegisterShot();
        Tap.Recover(FRangeRecoil::InitialRecovery);
        Burst.Recover(FRangeRecoil::InitialRecovery);
        const bool bRecoilValid = FMath::IsNearlyEqual(Tap.Penalty, FRangeRecoil::FirePenalty * 0.1) &&
            Burst.Penalty > 5 * Tap.Penalty && Burst.RecoverySeconds() == FRangeRecoil::FinalRecovery &&
            Burst.ShotKick().Pitch > Tap.ShotKick().Pitch;
        UE_LOG(LogTemp, Display, TEXT("Recoil recovery check %s"), bRecoilValid ? TEXT("PASS") : TEXT("FAIL"));
        bAimValid &= bRecoilValid;
    }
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
        if (InputTimeline && (Params.Key == EKeys::MouseX || Params.Key == EKeys::MouseY))
            InputTimeline->Axis(Params.Key == EKeys::MouseX, Params.AmountDepressed, Params.NumSamples, Params.EventTimestamp);
    }
    return Super::InputKey(Params);
}

void ARangeController::FlushPressedKeys()
{
    if (InputTimeline) InputTimeline->DiscardPending();
    if (ClickProbe) ClickProbe->Reset();
    PendingX = PendingY = PendingShots = 0;
    bWaitForTriggerRelease = true;
    Super::FlushPressedKeys();
}

void ARangeController::UpdateRotation(float DeltaTime)
{
    const FRotator Before = GetControlRotation();
    RotationBeforeInput = Before;
    if (PlayerInput)
    {
        if (InputTimeline) InputTimeline->SampleRotation();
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
    case 166: Key(EKeys::LeftControl, IE_Pressed); break;
    case 169: Key(EKeys::LeftControl, IE_Released); break;
    case 164: case 173: case 182: Key(EKeys::T, IE_Pressed); break;
    case 165: case 174: case 183: Key(EKeys::T, IE_Released); break;
    case 185: case 188: case 191: case 194: Key(EKeys::F6, IE_Pressed); break;
    case 186: case 189: case 192: case 195: Key(EKeys::F6, IE_Released); break;
    }
    if (CheckFrame >= 112 && CheckFrame < 120) Axis(EKeys::MouseX, -10);
    const ACharacter* PlayerCharacter = GetCharacter();
    if (CheckFrame <= 200 || !PlayerCharacter) return;
    const FVector VelocityUnits = PlayerCharacter->GetVelocity() / RangeRifle::Unit;
    const auto* Movement = CastChecked<URangeMovement>(PlayerCharacter->GetCharacterMovement());
    const double Lateral = VelocityUnits.Y;
    if (CheckFrame == 201) Key(EKeys::D, IE_Pressed);
    if (StrafeStage == 0 && Lateral >= RangeRifle::Speed - 0.1)
    {
        Key(EKeys::LeftMouseButton, IE_Pressed);
        StrafeStage = 1;
    }
    else if (StrafeStage == 1)
    {
        Key(EKeys::LeftMouseButton, IE_Released);
        Key(EKeys::D, IE_Released);
        Key(EKeys::A, IE_Pressed);
        StrafeStage = 2;
    }
    else if (StrafeStage == 2 && Lateral < 0)
    {
        Key(EKeys::A, IE_Released);
        StrafeStage = 3;
    }
    else if (StrafeStage == 3 && FMath::Abs(Lateral) < 0.01)
    {
        Key(EKeys::LeftMouseButton, IE_Pressed);
        StrafeStage = 4;
    }
    else if (StrafeStage == 4)
    {
        Key(EKeys::LeftMouseButton, IE_Released);
        StrafeStage = 5;
    }
    else if (StrafeStage == 5)
    {
        StepsBeforeWalk = Movement->GetStepCount();
        WalkStartX = PlayerCharacter->GetActorLocation().X;
        Key(EKeys::LeftShift, IE_Pressed);
        Key(EKeys::W, IE_Pressed);
        StrafeStage = 6;
    }
    else if (StrafeStage == 6 && PlayerCharacter->GetActorLocation().X - WalkStartX >= 220)
    {
        bAimValid &= VelocityUnits.X >= RangeRifle::WalkSpeed - 0.1 &&
            StepsBeforeWalk > 0 && StepsBeforeWalk == Movement->GetStepCount();
        bAimValid &= VelocityUnits.Size2D() <= RangeRifle::WalkSpeed + 0.1;
        Key(EKeys::LeftShift, IE_Released);
        Key(EKeys::W, IE_Released);
        Key(EKeys::SpaceBar, IE_Pressed);
        JumpCheckStartZ = PlayerCharacter->GetActorLocation().Z;
        StrafeStage = 7;
    }
    else if (StrafeStage == 7 && PlayerCharacter->GetCharacterMovement()->IsFalling())
    {
        bAimValid &= VelocityUnits.Z > 250 && VelocityUnits.Z <= RangeRifle::JumpImpulse;
        StrafeStage = 8;
    }
    else if (StrafeStage == 8)
    {
        const double Height = (PlayerCharacter->GetActorLocation().Z - JumpCheckStartZ) / RangeRifle::Unit;
        JumpCheckApex = FMath::Max(JumpCheckApex, Height);
        if (PlayerCharacter->GetCharacterMovement()->IsMovingOnGround())
        {
            bAimValid &= FMath::IsNearlyEqual(JumpCheckApex, 57.0, 3.0);
            JumpCheckLandedAt = FPlatformTime::Seconds();
            StrafeStage = 9;
        }
    }
    else if (StrafeStage == 9)
    {
        bAimValid &= PlayerCharacter->GetCharacterMovement()->IsMovingOnGround();
        if (FPlatformTime::Seconds() - JumpCheckLandedAt >= 0.1)
        {
            Key(EKeys::SpaceBar, IE_Released);
            FirstJumpApex = JumpCheckApex;
            StrafeStage = 10;
        }
    }
    else if (StrafeStage == 10)
    {
        Key(EKeys::SpaceBar, IE_Pressed);
        JumpCheckStartZ = PlayerCharacter->GetActorLocation().Z;
        JumpCheckApex = 0;
        StrafeStage = 11;
    }
    else if (StrafeStage == 11 && PlayerCharacter->GetCharacterMovement()->IsFalling())
    {
        Key(EKeys::SpaceBar, IE_Released);
        StrafeStage = 12;
    }
    else if (StrafeStage == 12)
    {
        const double Height = (PlayerCharacter->GetActorLocation().Z - JumpCheckStartZ) / RangeRifle::Unit;
        JumpCheckApex = FMath::Max(JumpCheckApex, Height);
        if (PlayerCharacter->GetCharacterMovement()->IsMovingOnGround())
        {
            bAimValid &= JumpCheckApex > 35 && JumpCheckApex < FirstJumpApex - 3;
            UE_LOG(LogTemp, Display, TEXT("Movement check jump height first=%.2f second=%.2f units"), FirstJumpApex, JumpCheckApex);
            bAimValid &= Movement->GetLandingCount() == 2;
            UE_LOG(LogTemp, Display, TEXT("Range sounds run=%d walk=%d landings=%d"), StepsBeforeWalk,
                Movement->GetStepCount() - StepsBeforeWalk, Movement->GetLandingCount());
            Key(EKeys::LeftMouseButton, IE_Pressed);
            BurstTestStart = FPlatformTime::Seconds();
            StrafeStage = 13;
        }
    }
    else if (StrafeStage == 13 && BurstShots >= 4)
    {
        Key(EKeys::LeftMouseButton, IE_Released);
        const double BurstSeconds = FPlatformTime::Seconds() - BurstTestStart;
        bAimValid &= BurstSeconds >= 0.299 && BurstShots == 4 &&
            GetMagazine().Rounds == FRangeMagazine::Capacity - BurstShots;
        UE_LOG(LogTemp, Display, TEXT("Range burst shots=%d hits=%d"), BurstShots, BurstHits);
        bAimValid &= Shots == 6;
        Key(EKeys::R, IE_Pressed);
        StrafeStage = 14;
    }
    else if (StrafeStage == 14)
    {
        Key(EKeys::R, IE_Released);
        Key(EKeys::B, IE_Pressed);
        StrafeStage = 15;
    }
    else if (StrafeStage == 15 && PlayerCharacter->GetCharacterMovement()->IsMovingOnGround())
    {
        Key(EKeys::B, IE_Released);
        Key(EKeys::LeftMouseButton, IE_Pressed);
        StrafeStage = 16;
    }
    else if (StrafeStage == 16 && BurstShots == 4)
    {
        Key(EKeys::LeftMouseButton, IE_Released);
        bAimValid &= TargetGear == ERangeGear::Vest && LastHit.RemainingArmor == 100 &&
            LastHit.PotentialDamage == 141 && Eliminations == 1 && LastHit.RemainingHealth == 0 && BurstDamage == 100 &&
            HeadHits == 1 && BurstHits == 1 && HitMask == 1 && HeadMask == 1;
        UE_LOG(LogTemp, Display, TEXT("Range damage burst hits=%d hp=%d damage=%d KOs=%d"),
            BurstHits, LastHit.RemainingHealth, BurstDamage, Eliminations);
        StrafeStage = 17;
    }
    else if (StrafeStage == 17)
    {
        Key(EKeys::B, IE_Pressed);
        StrafeStage = 18;
    }
    else if (StrafeStage == 18)
    {
        Key(EKeys::B, IE_Released);
        Key(EKeys::R, IE_Pressed);
        StrafeStage = 19;
    }
    else if (StrafeStage == 19)
    {
        Key(EKeys::R, IE_Released);
        if (!PlayerCharacter->GetCharacterMovement()->IsMovingOnGround()) return;
        Key(EKeys::LeftMouseButton, IE_Pressed);
        StrafeStage = 20;
    }
    else if (StrafeStage == 20)
    {
        Key(EKeys::LeftMouseButton, IE_Released);
        bAimValid &= TargetGear == ERangeGear::VestHelmet && LastHit.PotentialDamage == 109 &&
            LastHit.RemainingArmor == 84 && Eliminations == 1 && LastHit.HealthDamage == 100;
        UE_LOG(LogTemp, Display, TEXT("Helmet hit damage=%d armor=%d distance=%.1f cm"),
            LastHit.PotentialDamage, LastHit.RemainingArmor, LastHit.DistanceCm);
        ConsoleCommand(TEXT("Shot"));
        StrafeStage = 21;
    }
    else if (StrafeStage == 21)
    {
        Key(EKeys::F7, IE_Pressed);
        StrafeStage = 22;
    }
    else if (StrafeStage == 22)
    {
        Key(EKeys::F7, IE_Released);
        ARangeMode* Mode = GetWorld()->GetAuthGameMode<ARangeMode>();
        if (Mode) Mode->ResetDummies();
        bAimValid &= FiringStation == 2 && FMath::IsNearlyEqual(PlayerCharacter->GetActorLocation().X, -3000., 1.) &&
            Mode && Mode->CheckDistanceLane();
        StrafeStage = 23;
    }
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
    const ACharacter* PlayerCharacter = GetCharacter();
    bCrouched = PlayerCharacter && PlayerCharacter->bIsCrouched;
    Weapon.Recover(DeltaTime, bCrouched);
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
            if (BenchmarkStart > 0)
            {
                BenchmarkGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
                BenchmarkRenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
                ++BenchmarkCpuSamples;
                const uint32 GpuCycles = RHIGetGPUFrameCycles();
                if (GpuCycles > 0)
                {
                    BenchmarkGpuMs += FPlatformTime::ToMilliseconds(GpuCycles);
                    ++BenchmarkGpuSamples;
                }
            }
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
            UE_LOG(LogTemp, Display, TEXT("Range stage times Game=%.3f ms Render=%.3f ms GPU=%.3f ms CPU_samples=%d GPU_samples=%d"),
                BenchmarkGameMs / FMath::Max(1, BenchmarkCpuSamples), BenchmarkRenderMs / FMath::Max(1, BenchmarkCpuSamples),
                BenchmarkGpuSamples > 0 ? BenchmarkGpuMs / BenchmarkGpuSamples : -1., BenchmarkCpuSamples, BenchmarkGpuSamples);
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
        bAimValid &= BurstHits == 4 && BurstShots == 6 && HitMask == 27 && HeadMask == 25 &&
            LastZone == TEXT("MISS");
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
        bAimValid &= BurstShots == 0 && BurstHits == 0 && LastZone.IsEmpty();
        bAimValid &= bMoved && Shots == 0 && RangePawn
            && RangePawn->GetActorLocation().Size2D() < 1 && GetControlRotation().IsNearlyZero();
    }
    if (bCheck && (StrafeStage == 23 || CheckFrame >= 8000))
    {
        const bool bPassed = bAimValid && StrafeStage == 23 && Shots == 1;
        UE_LOG(LogTemp, Display, TEXT("RangeCheck %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"));
        ConsoleCommand(TEXT("Quit"));
        return;
    }
    if (!RangePawn) return;
    ARangeMode* Mode = GetWorld()->GetAuthGameMode<ARangeMode>();
    if (Mode)
    {
        Mode->UpdateDummies(DeltaTime);
        if (WasInputKeyJustPressed(EKeys::B))
        {
            switch (Mode->Gear)
            {
                case ERangeGear::None: Mode->Gear = ERangeGear::Vest; break;
                case ERangeGear::Vest: Mode->Gear = ERangeGear::VestHelmet; break;
                case ERangeGear::VestHelmet: Mode->Gear = ERangeGear::None; break;
            }
            Mode->ResetDummies();
            LastHit = {};
        }
        TargetGear = Mode->Gear;
    }

    if (bCheck && (CheckFrame == 168 || CheckFrame == 171))
        bAimValid &= bCrouched == (CheckFrame == 168);
    if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
        RangePawn->Crouch();
    else
        RangePawn->UnCrouch();
    URangeMovement* Movement = CastChecked<URangeMovement>(RangePawn->GetCharacterMovement());
    Movement->bQuietWalk = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    if (WasInputKeyJustPressed(EKeys::SpaceBar))
        RangePawn->Jump();
    if (!IsInputKeyDown(EKeys::SpaceBar))
        RangePawn->StopJumping();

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
    const bool bReset = WasInputKeyJustPressed(EKeys::R);
    if (bReset || WasInputKeyJustPressed(EKeys::F7))
    {
        FiringStation = bReset ? 1 : (FiringStation + 1) % 3;
        constexpr double StationX[] = {500., 0., -3000.};
        const double ResetHeight = bCrouched ? RangePawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 6.0 : 94.0;
        RangePawn->TeleportTo(FVector(StationX[FiringStation], 0, ResetHeight), FRotator::ZeroRotator);
        Movement->StopMovementImmediately();
        Movement->ResetStamina();
        RangePawn->StopJumping();
        SetControlRotation(FRotator::ZeroRotator);
    }
    if (bReset)
    {
        Shots = Hits = 0;
        HeadHits = 0;
        BurstHits = BurstShots = 0;
        BurstDamage = Eliminations = 0;
        LastHit = {};
        if (Mode) Mode->ResetDummies();
        HitMask = HeadMask = 0;
        LastZone.Reset();
        Weapon.Reset();
        PendingShots = 0;
        bWaitForTriggerRelease = IsInputKeyDown(EKeys::LeftMouseButton);
        TargetPhase = 0;
        MarkerTime = 0;
    }
    const bool bToggleTarget = WasInputKeyJustPressed(EKeys::T);
    if (bToggleTarget) TargetSpeed = (TargetSpeed + 1) % 3;
    if (TargetSpeed || bToggleTarget)
    {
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
                const bool bDamageValid = Mode->CheckDummies();
                UE_LOG(LogTemp, Display, TEXT("Target damage speed=%d %s"), TargetSpeed,
                    bDamageValid ? TEXT("PASS") : TEXT("FAIL"));
                bAimValid &= bDamageValid;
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
        if (InputTimeline) InputTimeline->CameraReady();
        SpeedUnits = GetPawn()->GetVelocity().Size2D() / RangeRifle::Unit;
        const ACharacter* PlayerCharacter = GetCharacter();
        bCrouched = PlayerCharacter && PlayerCharacter->bIsCrouched;
        if (PlayerCharacter)
        {
            const auto* Movement = CastChecked<URangeMovement>(PlayerCharacter->GetCharacterMovement());
            bInAir = Movement->IsFalling();
            StaminaPenalty = Movement->GetStaminaPenalty();
            bQuietWalk = Movement->bQuietWalk && !bCrouched && !bInAir;
            AirPenalty = bInAir ? RangeRifle::AirInaccuracy(Movement->Velocity.Z / RangeRifle::Unit) : 0;
        }
        if (bCheck && StrafeStage < 13)
        {
            for (int32 Index = 0; Index < PendingShots; ++Index) Shoot(Index);
        }
        else if (PlayerInput && LastTime != LastWeaponTick)
        {
            LastWeaponTick = LastTime;
            const bool bHeld = IsInputKeyDown(EKeys::LeftMouseButton);
            const bool bCanFire = !bWaitForTriggerRelease;
            if (!bHeld) bWaitForTriggerRelease = false;
            bool bStartedBurst = false;
            if (Weapon.TickTrigger(LastTime, bCanFire && PendingShots > 0, bCanFire && bHeld,
                WasInputKeyJustPressed(EKeys::E), bStartedBurst))
            {
                if (bStartedBurst)
                {
                    BurstHits = BurstShots = 0;
                    BurstDamage = 0;
                    LastHit = {};
                    HitMask = HeadMask = 0;
                }
                Shoot(PendingShots > 0 ? 0 : INDEX_NONE);
            }
        }
    }
    if (ClickProbe) ClickProbe->Reset();
    PendingShots = 0;
    if (bStopAfterCamera) SaveCapture();
}

void ARangeController::Shoot(int32 Index)
{
    const FVector Origin = PlayerCameraManager->GetCameraLocation();
    const bool bInputTest = bCheck && CheckFrame <= 200;
    const bool bApplyKick = !bCheck || StrafeStage >= 13;
    const double MovementInaccuracy = RangeRifle::Inaccuracy(SpeedUnits, bCrouched, bQuietWalk) + AirPenalty;
    const FRangeShot Shot = Weapon.MakeShot(MovementInaccuracy, !bInputTest, bApplyKick);
    // Both traces use the same shot so only the aim timestamp differs.
    const FVector LocalRay = Shot.LocalDirection;
    const FVector Aim = PlayerCameraManager->GetCameraRotation().RotateVector(LocalRay);
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RangeShot), true, GetPawn());
    GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Aim * RangeRifle::RangeCm, ECC_Visibility, Params);
    AActor* Target = Hit.GetActor();
    const bool bHit = Target && Target->ActorHasTag(TEXT("Dummy"));
    const FString Zone = bHit ? Target->Tags.Last().ToString() : TEXT("Miss");
    ++Shots;
    if (bCheck && !bInputTest && StrafeStage < 13)
    {
        bAimValid &= Shots == 1 ? SpeedUnits >= RangeRifle::Speed - 0.1 && Shot.SpreadOffset > RangeRifle::Standing + RangeRifle::Spread
            : SpeedUnits < 0.01 && Shot.Inaccuracy < RangeRifle::Standing + 0.0078;
        bAimValid &= Shot.SpreadOffset <= Shot.Inaccuracy + RangeRifle::Spread;
        UE_LOG(LogTemp, Display, TEXT("Strafe shot %d speed=%.2f radius=%.6f offset=%.6f"),
            Shots, SpeedUnits, Shot.Inaccuracy, Shot.SpreadOffset);
    }
    if (bInputTest)
    {
        bAimValid &= (Shots == 1 && Zone == TEXT("Head"))
            || (Shots == 2 && Zone == TEXT("Torso"))
            || (Shots == 3 && Zone == TEXT("Miss"))
            || ((Shots == 4 || Shots == 5) && Zone == TEXT("Head"))
            || (Shots == 6 && Zone == TEXT("Miss"));
    }
    if (bHit) ++Hits;
    if (Zone == TEXT("Head")) ++HeadHits;
    if (BurstShots < FRangeMagazine::Capacity)
    {
        if (bHit)
        {
            ++BurstHits;
            HitMask |= 1u << BurstShots;
        }
        if (Zone == TEXT("Head")) HeadMask |= 1u << BurstShots;
        ++BurstShots;
        LastZone = Zone.ToUpper();
    }
    MarkerTime = bHit ? 0.16f : 0.f;
    if (bRecording)
    {
        const FVector Point = Hit.ImpactPoint;
        FString Row = FString::Printf(TEXT("%d,%llu,%.3f,%.3f,%.3f,%.7f,%.7f,%.7f,%s,%.3f,%.3f,%.3f"),
            Samples.Num(), GFrameCounter, Origin.X, Origin.Y, Origin.Z, Aim.X, Aim.Y, Aim.Z,
            *Zone, Point.X, Point.Y, Point.Z);
        const FRangeClick* Click = ClickProbe && Index != INDEX_NONE ? ClickProbe->Match(Index, PendingShots,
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
            GetWorld()->LineTraceSingleByChannel(ProbeHit, Origin, Origin + AtPress.RotateVector(LocalRay) * RangeRifle::RangeCm,
                ECC_Visibility, Params);
            const AActor* ProbeTarget = ProbeHit.GetActor();
            const FString ProbeZone = ProbeTarget && ProbeTarget->ActorHasTag(TEXT("Dummy"))
                ? ProbeTarget->Tags.Last().ToString() : TEXT("Miss");
            Row += FString::Printf(TEXT(",%s,%.6f,%.6f,%.6f,%s"), bCheck ? TEXT("Synthetic") : TEXT("Slate"),
                Click->TimeMs, FRotator::NormalizeAxis(AtPress.Yaw), AtPress.Pitch, *ProbeZone);
        }
        else
        {
            Row += ClickProbe && Index != INDEX_NONE ? TEXT(",Unmatched,,,,") : TEXT(",Off,,,,");
        }
        ShotRows.Add(MoveTemp(Row));
    }
    // Both aim traces must see the same target before a lethal shot hides it.
    if (bHit && !bInputTest)
    {
        if (ARangeMode* Mode = GetWorld()->GetAuthGameMode<ARangeMode>())
        {
            LastHit = Mode->HitDummy(Hit);
            BurstDamage += LastHit.HealthDamage;
            if (LastHit.HealthDamage > 0 && LastHit.RemainingHealth == 0) ++Eliminations;
        }
    }
}

void ARangeController::StartCapture()
{
    Samples.Reset();
    if (FParse::Param(FCommandLine::Get(), TEXT("RangeInputTiming")))
        InputTimeline = MakeShared<FRangeInputTimeline>();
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
        && FFileHelper::SaveStringArrayToFile(ShotRows, *(Base + TEXT("-shots.csv")))
        && (!InputTimeline || InputTimeline->Save(Base, bCheck));
    InputTimeline.Reset();
    Status = bSaved ? TEXT("SAVED") : TEXT("WRITE ERROR");
    UE_LOG(LogTemp, Display, TEXT("Capture %s: %d samples %s"), *Status, Samples.Num(), *Base);
}

void ARangeController::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bRecording) SaveCapture();
    Super::EndPlay(Reason);
}
