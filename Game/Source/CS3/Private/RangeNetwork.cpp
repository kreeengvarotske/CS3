#include "RangeNetwork.h"
#include "RangeDamage.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    FVector SpawnPoint(int32 Slot)
    {
        return FVector(Slot * 1000.0, Slot == 0 ? -170.0 : 170.0, 94.0);
    }

    constexpr double MoveProofDistance = 120.0;
}

ARangeNetPawn::ARangeNetPawn(const FObjectInitializer& Init) : Super(Init)
{
    bReplicates = true;
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PracticeBody"));
    Body->SetupAttachment(GetCapsuleComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Body->SetStaticMesh(Cube.Object);
    Body->SetRelativeScale3D(FVector(0.55, 0.55, 1.7));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetOwnerNoSee(true);
}

void ARangeNetPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARangeNetPawn, Slot);
    DOREPLIFETIME(ARangeNetPawn, Health);
    DOREPLIFETIME(ARangeNetPawn, Armor);
    DOREPLIFETIME_CONDITION(ARangeNetPawn, LastServerPose, COND_SkipOwner);
}

FRangePose ARangeNetPawn::CurrentPose() const
{
    FRangePose Pose;
    Pose.Center = GetActorLocation();
    Pose.Time = GetWorld()->GetTimeSeconds();
    Pose.HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Pose.Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
    return Pose;
}

void ARangeNetPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority())
    {
        if (Health <= 0) return;
        const FRangePose Pose = CurrentPose();
        if (!PoseHistory.IsEmpty() && Pose.Time - PoseHistory.Last().Time < 1.0 / 128) return;
        StorePose(Pose);
        LastServerPose = Pose;
    }
    else if (!IsLocallyControlled() && !PoseHistory.IsEmpty())
    {
        const auto* State = GetWorld()->GetGameState();
        const double ViewTime = State ? State->GetServerWorldTimeSeconds() - RangeRewind::Interpolation : LastServerPose.Time;
        if (!SamplePose(ViewTime, DisplayedPose)) DisplayedPose = PoseHistory[0];
        Body->SetWorldLocation(DisplayedPose.Center);
    }
}

void ARangeNetPawn::OnRep_ServerPose()
{
    if (LastServerPose.Time >= 0) StorePose(LastServerPose);
}

void ARangeNetPawn::StorePose(const FRangePose& Pose)
{
    if (!PoseHistory.IsEmpty() && Pose.Time <= PoseHistory.Last().Time) return;
    if (!PoseHistory.IsEmpty() && Pose.Time - PoseHistory.Last().Time < 1.0 / 128) return;
    if (!PoseHistory.IsEmpty() && FVector::DistSquared(PoseHistory.Last().Center, Pose.Center) > FMath::Square(128.0))
        PoseHistory.Reset(); // A discontinuity must never create a hittable path through the map.
    while (PoseHistory.Num() >= 2 && PoseHistory[1].Time < Pose.Time - RangeRewind::MaxHistory)
        PoseHistory.RemoveAt(0, 1, EAllowShrinking::No);
    PoseHistory.Add(Pose);
}

bool ARangeNetPawn::SamplePose(double Time, FRangePose& Result) const
{
    if (PoseHistory.IsEmpty() || Time < PoseHistory[0].Time) return false;
    for (int32 Index = PoseHistory.Num() - 1; Index >= 0; --Index)
    {
        const FRangePose& Earlier = PoseHistory[Index];
        if (Earlier.Time > Time) continue;
        if (Index == PoseHistory.Num() - 1)
        {
            Result = HasAuthority() ? CurrentPose() : Earlier;
            return true;
        }
        const FRangePose& Later = PoseHistory[Index + 1];
        const double Alpha = (Time - Earlier.Time) / (Later.Time - Earlier.Time);
        Result = Earlier;
        Result.Time = Time;
        Result.Center = FMath::Lerp(Earlier.Center, Later.Center, Alpha);
        Result.HalfHeight = FMath::Lerp(Earlier.HalfHeight, Later.HalfHeight, Alpha);
        Result.Radius = FMath::Lerp(Earlier.Radius, Later.Radius, Alpha);
        return true;
    }
    return false;
}

ARangeNetState::ARangeNetState()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Arena")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto AddSurface = [&](const TCHAR* Name, FVector Location, FVector Scale)
    {
        auto* Surface = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
        Surface->SetupAttachment(GetRootComponent());
        Surface->SetStaticMesh(Cube.Object);
        Surface->SetRelativeLocation(Location);
        Surface->SetRelativeScale3D(Scale);
        Surface->SetCollisionProfileName(TEXT("BlockAll"));
    };
    AddSurface(TEXT("Floor"), FVector(1000, 0, -10), FVector(44, 18, 0.2));
    AddSurface(TEXT("Back"), FVector(-1200, 0, 200), FVector(0.2, 18, 4));
    AddSurface(TEXT("Front"), FVector(3200, 0, 200), FVector(0.2, 18, 4));
    AddSurface(TEXT("LeftWall"), FVector(1000, -900, 200), FVector(44, 0.2, 4));
    AddSurface(TEXT("RightWall"), FVector(1000, 900, 200), FVector(44, 0.2, 4));
    auto* Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("ArenaLight"));
    Sun->SetupAttachment(GetRootComponent());
    Sun->SetRelativeRotation(FRotator(-50, -30, 0));
    Sun->SetIntensity(4);
    Sun->SetCastShadows(false);
}

void ARangeNetHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* PC = Cast<ARangeNetController>(PlayerOwner);
    const auto* PlayerPawn = PC ? Cast<ARangeNetPawn>(PC->GetPawn()) : nullptr;
    if (!Canvas || !PlayerPawn) return;
    DrawRect(FLinearColor(0.02, 0.03, 0.05, 0.9), 24, 24, 320, 66);
    DrawText(FString::Printf(TEXT("HP %d    AP %d    %s"), PlayerPawn->Health, PlayerPawn->Armor,
        PC->bReloading ? TEXT("RELOADING") : *FString::Printf(TEXT("AMMO %d"), PC->Ammo)),
        FLinearColor::White, 40, 35, GEngine->GetMediumFont());
    DrawText(FString::Printf(TEXT("SERVER SHOTS %d    E RELOAD"), PC->ServerShots),
        FLinearColor::White, 40, 60, GEngine->GetMediumFont());
    const float X = Canvas->SizeX * 0.5f;
    const float Y = Canvas->SizeY * 0.5f;
    DrawRect(FLinearColor(0.12, 1, 0.72), X - 7, Y - 1, 14, 2);
    DrawRect(FLinearColor(0.12, 1, 0.72), X - 1, Y - 7, 2, 14);
}

ARangeNetMode::ARangeNetMode()
{
    GameStateClass = ARangeNetState::StaticClass();
    DefaultPawnClass = ARangeNetPawn::StaticClass();
    PlayerControllerClass = ARangeNetController::StaticClass();
    HUDClass = ARangeNetHUD::StaticClass();
}

void ARangeNetMode::RestartPlayer(AController* NewPlayer)
{
    if (!NewPlayer || NewPlayer->GetPawn()) return;
    bool Used[2] = {};
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
        if (It->Slot >= 0 && It->Slot < 2) Used[It->Slot] = true;
    const int32 Slot = !Used[0] ? 0 : !Used[1] ? 1 : INDEX_NONE;
    if (Slot == INDEX_NONE) return;
    RestartPlayerAtTransform(NewPlayer, FTransform(FRotator(0, Slot == 0 ? 0 : 180, 0), SpawnPoint(Slot)));
    if (auto* PlayerPawn = Cast<ARangeNetPawn>(NewPlayer->GetPawn()))
    {
        PlayerPawn->Slot = Slot;
        PlayerPawn->ForceNetUpdate();
        UE_LOG(LogTemp, Display, TEXT("Net range joined slot=%d"), Slot);
    }
}

void ARangeNetController::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) Weapon.Initialize(FMath::Rand());
    if (HasAuthority() && FParse::Param(FCommandLine::Get(), TEXT("NetRewindCheck")))
        ensureAlwaysMsgf(RangeRewind::Check(), TEXT("Network rewind math failed"));
    if (IsLocalController())
    {
        SetInputMode(FInputModeGameOnly());
        bNetworkCheck = FParse::Param(FCommandLine::Get(), TEXT("NetRangeCheck"));
        bMovingCheck = bNetworkCheck && FParse::Param(FCommandLine::Get(), TEXT("NetMovingCheck"));
    }
}

void ARangeNetController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ARangeNetController, Ammo, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARangeNetController, ServerShots, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARangeNetController, bReloading, COND_OwnerOnly);
}

void ARangeNetController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    auto* PlayerPawn = Cast<ARangeNetPawn>(GetPawn());
    if (!IsLocalController() || !PlayerPawn) return;
    if (bNetworkCheck)
    {
        RunNetworkCheck(*PlayerPawn);
        return;
    }
    if (PlayerPawn->Health <= 0) return;

    if (PlayerInput)
    {
        const double Yaw = PlayerInput->GetRawKeyValue(EKeys::MouseX) * 0.05;
        const double Pitch = PlayerInput->GetRawKeyValue(EKeys::MouseY) * 0.05;
        FRotator Aim = GetControlRotation();
        Aim.Yaw = FRotator::NormalizeAxis(Aim.Yaw + Yaw);
        Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch + Pitch), -89., 89.);
        SetControlRotation(Aim);
    }
    const FRotator Heading(0, GetControlRotation().Yaw, 0);
    CastChecked<URangeMovement>(PlayerPawn->GetCharacterMovement())->bQuietWalk =
        IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    PlayerPawn->AddMovementInput(Heading.Vector(), int(IsInputKeyDown(EKeys::W)) - int(IsInputKeyDown(EKeys::S)));
    PlayerPawn->AddMovementInput(Heading.RotateVector(FVector::RightVector),
        int(IsInputKeyDown(EKeys::D)) - int(IsInputKeyDown(EKeys::A)));
    if (IsInputKeyDown(EKeys::LeftControl)) PlayerPawn->Crouch();
    else PlayerPawn->UnCrouch();
    if (WasInputKeyJustPressed(EKeys::SpaceBar)) PlayerPawn->Jump();
    if (!IsInputKeyDown(EKeys::SpaceBar)) PlayerPawn->StopJumping();

    const bool bHeld = IsInputKeyDown(EKeys::LeftMouseButton);
    if (bHeld != bLastLocalTrigger)
    {
        bLastLocalTrigger = bHeld;
        SendTrigger(bHeld);
    }
    else if (!bHeld && WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        SendTrigger(true);
        SendTrigger(false);
    }
    if (WasInputKeyJustPressed(EKeys::E)) ServerReload();
}

void ARangeNetController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    if (IsLocalController() && bLastLocalTrigger)
    {
        bLastLocalTrigger = false;
        SendTrigger(false);
    }
}

void ARangeNetController::SendTrigger(bool bHeld)
{
    const auto* State = GetWorld()->GetGameState();
    double ViewTime = State ? State->GetServerWorldTimeSeconds() - RangeRewind::Interpolation : -1;
    if (bHeld)
        for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
            if (*It != GetPawn() && It->Health > 0 && It->DisplayedPose.Time >= 0)
                ViewTime = It->DisplayedPose.Time;
    ServerTrigger(bHeld, GetControlRotation(), ViewTime);
}

void ARangeNetController::ServerTrigger_Implementation(bool bHeld, FRotator Aim, double ViewTime)
{
    const auto* PlayerPawn = Cast<ARangeNetPawn>(GetPawn());
    if (!PlayerPawn || PlayerPawn->Health <= 0) return;
    if (bHeld && !bTriggerHeld)
    {
        if (Aim.ContainsNaN()) return;
        PressAim = FRotator(FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch), -89., 89.),
            FRotator::NormalizeAxis(Aim.Yaw), 0);
        PressViewTime = ViewTime;
        bTriggerPressed = true;
    }
    bTriggerHeld = bHeld;
}

void ARangeNetController::ServerReload_Implementation()
{
    bReloadRequested = true;
}

void ARangeNetController::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;
    auto* PlayerPawn = Cast<ARangeNetPawn>(GetPawn());
    if (!PlayerPawn || PlayerPawn->Health <= 0)
    {
        bTriggerHeld = bTriggerPressed = bReloadRequested = false;
        return;
    }
    if (!bMovementReported && PlayerPawn->Slot != INDEX_NONE &&
        PlayerPawn->GetActorLocation().X >= SpawnPoint(PlayerPawn->Slot).X + MoveProofDistance)
    {
        bMovementReported = true;
        UE_LOG(LogTemp, Display, TEXT("Net range server movement slot=%d"), PlayerPawn->Slot);
    }
    const auto* Movement = CastChecked<URangeMovement>(PlayerPawn->GetCharacterMovement());
    const double Speed = Movement->Velocity.Size2D() / RangeRifle::Unit;
    if (!bQuietWalkReported && Movement->bQuietWalk && FMath::IsNearlyEqual(Speed, RangeRifle::WalkSpeed, 0.5))
    {
        bQuietWalkReported = true;
        UE_LOG(LogTemp, Display, TEXT("Net range server quiet walk slot=%d speed=%.1f"), PlayerPawn->Slot, Speed);
    }
    Weapon.Recover(DeltaSeconds, PlayerPawn->bIsCrouched);
    bool bUnusedBurst = false;
    if (Weapon.TickTrigger(GetWorld()->GetTimeSeconds(), bTriggerPressed, bTriggerHeld, bReloadRequested, bUnusedBurst))
        FireOnServer(*PlayerPawn);
    Ammo = Weapon.GetMagazine().Rounds;
    bReloading = Weapon.GetMagazine().IsReloading();
    bTriggerPressed = bReloadRequested = false;
}

void ARangeNetController::FireOnServer(ARangeNetPawn& Shooter)
{
    const auto* Movement = Shooter.GetCharacterMovement();
    const FVector Velocity = Movement->Velocity / RangeRifle::Unit;
    const bool bQuietWalk = Movement->IsMovingOnGround() && CastChecked<URangeMovement>(Movement)->bQuietWalk;
    const double Inaccuracy = RangeRifle::Inaccuracy(Velocity.Size2D(), Shooter.bIsCrouched, bQuietWalk) +
        (Movement->IsFalling() ? RangeRifle::AirInaccuracy(Velocity.Z) : 0);
    const auto Shot = Weapon.MakeShot(Inaccuracy, true, true);
    const FVector Origin = Shooter.GetPawnViewLocation();
    const FRotator Aim = bTriggerPressed ? PressAim : GetControlRotation();
    const FVector End = Origin + Aim.RotateVector(Shot.LocalDirection) * RangeRifle::RangeCm;
    ++ServerShots;
    const auto* State = GetPlayerState<APlayerState>();
    const double PingMs = State ? State->GetPingInMilliseconds() : 0;
    const double Now = GetWorld()->GetTimeSeconds();
    const double RewindTime = RangeRewind::SelectTime(Now, PingMs / 1000, bTriggerPressed ? PressViewTime : -1);
    const bool bCompare = FParse::Param(FCommandLine::Get(), TEXT("NetRewindCheck"));
    const bool bRewindEnabled = !FParse::Param(FCommandLine::Get(), TEXT("NetNoRewind"));
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NetRangeShot), true, &Shooter);
    TArray<ARangeNetPawn*, TInlineAllocator<2>> Targets;
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
    {
        Params.AddIgnoredActor(*It);
        if (*It != &Shooter && It->Health > 0) Targets.Add(*It);
    }
    FHitResult WorldHit;
    const FVector TraceEnd = GetWorld()->LineTraceSingleByChannel(WorldHit, Origin, End, ECC_Visibility, Params)
        ? WorldHit.ImpactPoint : End;
    auto FindTarget = [&](bool bRewind, FVector& Impact, FRangePose& TargetPose)
    {
        ARangeNetPawn* Best = nullptr;
        double BestDistSq = FVector::DistSquared(Origin, TraceEnd);
        for (auto* Candidate : Targets)
        {
            FRangePose Pose = Candidate->CurrentPose();
            if (bRewind) Candidate->SamplePose(RewindTime, Pose);
            FVector Point;
            if (!Pose.Intersect(Origin, TraceEnd, Point)) continue;
            const double DistSq = FVector::DistSquared(Origin, Point);
            if (DistSq >= BestDistSq) continue;
            Best = Candidate;
            BestDistSq = DistSq;
            Impact = Point;
            TargetPose = Pose;
        }
        return Best;
    };
    FVector Impact = FVector::ZeroVector;
    FRangePose TargetPose;
    auto* Target = FindTarget(bRewindEnabled, Impact, TargetPose);
    if (bCompare)
    {
        FVector OtherImpact;
        FRangePose OtherPose;
        const bool bAlternateHit = FindTarget(!bRewindEnabled, OtherImpact, OtherPose) != nullptr;
        UE_LOG(LogTemp, Display, TEXT("Net rewind compare live=%d rewind=%d applied=%d age_ms=%.1f ping_ms=%.1f"),
            bRewindEnabled ? bAlternateHit : Target != nullptr, bRewindEnabled ? Target != nullptr : bAlternateHit,
            Target != nullptr, (Now - RewindTime) * 1000, PingMs);
    }
    if (!Target) return;

    const double Height = (Impact.Z - TargetPose.Center.Z) / TargetPose.HalfHeight;
    const FName Zone = Height > 0.62 ? TEXT("Head") : Height < -0.3 ? TEXT("Leg") :
        Height < 0.05 ? TEXT("Hip") : TEXT("Torso");
    const auto Damage = RangeRifle::ResolveHit(Zone, FVector::Dist(Origin, Impact), Target->Health, Target->Armor, true);
    Target->Health = Damage.RemainingHealth;
    Target->Armor = Damage.RemainingArmor;
    Target->ForceNetUpdate();
    if (Target->Health == 0)
    {
        Target->GetCharacterMovement()->DisableMovement();
        Target->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    }
    UE_LOG(LogTemp, Display, TEXT("Net range server hit attacker=%d victim=%d zone=%s damage=%d hp=%d ap=%d"),
        Shooter.Slot, Target->Slot, *Zone.ToString(), Damage.HealthDamage, Target->Health, Target->Armor);
}

void ARangeNetController::RunNetworkCheck(ARangeNetPawn& PlayerPawn)
{
    if (bCheckReported || PlayerPawn.Slot == INDEX_NONE) return;
    ARangeNetPawn* Other = nullptr;
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
        if (*It != &PlayerPawn && It->Slot != INDEX_NONE) { Other = *It; break; }
    if (!Other) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (CheckStarted == 0)
    {
        CheckStarted = Now;
        UE_LOG(LogTemp, Display, TEXT("Net range client ready slot=%d position=%s remote=%s"),
            PlayerPawn.Slot, *PlayerPawn.GetActorLocation().ToCompactString(), *Other->GetActorLocation().ToCompactString());
    }
    const double Travel = PlayerPawn.GetActorLocation().X - SpawnPoint(PlayerPawn.Slot).X;
    const double RemoteTravel = Other->GetActorLocation().X - SpawnPoint(Other->Slot).X;
    CastChecked<URangeMovement>(PlayerPawn.GetCharacterMovement())->bQuietWalk = Travel >= 250 && Travel < 450;
    if (Travel < 450 && Now - CheckStarted < 5)
        PlayerPawn.AddMovementInput(FVector::ForwardVector);
    if (bMovingCheck && PlayerPawn.Slot == 1 && Travel >= 450 && PlayerPawn.GetActorLocation().Y < 700)
        PlayerPawn.AddMovementInput(FVector::RightVector);
    bSawRemoteMove |= Other->GetActorLocation().X >= SpawnPoint(Other->Slot).X + MoveProofDistance;
    const bool bMoved = PlayerPawn.GetActorLocation().X >= SpawnPoint(PlayerPawn.Slot).X + MoveProofDistance;
    if (bMovingCheck)
    {
        if (PlayerPawn.Slot == 0 && CheckStage == 0 && Travel >= 450 && bSawRemoteMove &&
            PlayerPawn.GetVelocity().Size2D() < 5 && Other->DisplayedPose.Center.Y >= 330 &&
            Other->DisplayedPose.Center.Y < 620)
        {
            const FRangePose& Seen = Other->DisplayedPose;
            const FVector AimPoint = Seen.Center + FVector(0, 0, 17);
            const FRotator Aim = (AimPoint - PlayerPawn.GetPawnViewLocation()).Rotation();
            SetControlRotation(Aim);
            ServerTrigger(true, Aim, Seen.Time);
            ServerTrigger(false, Aim, Seen.Time);
            CheckStage = 1;
        }
        const auto& Victim = PlayerPawn.Slot == 0 ? *Other : PlayerPawn;
        if (bMoved && bSawRemoteMove && Victim.Health > 0 && Victim.Health < 100 &&
            (PlayerPawn.Slot == 1 || (ServerShots == 1 && Ammo == FRangeMagazine::Capacity - 1)))
        {
            UE_LOG(LogTemp, Display, TEXT("Net range client PASS slot=%d moving=1 hp=%d ap=%d"),
                PlayerPawn.Slot, Victim.Health, Victim.Armor);
            bCheckReported = true;
        }
    }
    else if (PlayerPawn.Slot == 0 && Travel >= 450 && RemoteTravel >= 445 &&
        PlayerPawn.GetVelocity().Size2D() < 5 && bSawRemoteMove)
    {
        const FVector AimPoint = Other->GetActorLocation() + FVector(0, 0, 17);
        SetControlRotation((AimPoint - PlayerPawn.GetPawnViewLocation()).Rotation());
        if (CheckStage == 0) { SendTrigger(true); CheckStage = 1; }
        if (CheckStage == 1 && Other->Health == 0)
        {
            SendTrigger(false);
            ServerReload();
            CheckStage = 2;
        }
        if (CheckStage == 2 && !bReloading && Ammo == FRangeMagazine::Capacity && ServerShots > 0)
        {
            UE_LOG(LogTemp, Display, TEXT("Net range client PASS slot=0 remote=1 hp=%d ap=%d ammo=%d shots=%d"),
                Other->Health, Other->Armor, Ammo, ServerShots);
            bCheckReported = true;
        }
    }
    else if (PlayerPawn.Slot == 1 && bMoved && bSawRemoteMove && PlayerPawn.Health == 0 && PlayerPawn.Armor < 100)
    {
        UE_LOG(LogTemp, Display, TEXT("Net range client PASS slot=1 remote=0 hp=%d ap=%d"), PlayerPawn.Health, PlayerPawn.Armor);
        bCheckReported = true;
    }
    if (!bCheckReported && Now - CheckStarted > 15)
    {
        UE_LOG(LogTemp, Error, TEXT("Net range client FAIL slot=%d position=%s remote=%s movement=%d remoteMove=%d shots=%d stage=%d"),
            PlayerPawn.Slot, *PlayerPawn.GetActorLocation().ToCompactString(), *Other->GetActorLocation().ToCompactString(),
            bMoved, bSawRemoteMove, ServerShots, CheckStage);
        bCheckReported = true;
        ConsoleCommand(TEXT("Quit"));
    }
}
