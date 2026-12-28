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
#include "Materials/MaterialInstanceDynamic.h"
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

    void SetRangeColor(UStaticMeshComponent& Mesh, UMaterialInterface* Material, FColor Color)
    {
        if (auto* Instance = Mesh.CreateDynamicMaterialInstance(0, Material))
            Instance->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Color));
    }
}

ARangeNetPawn::ARangeNetPawn(const FObjectInitializer& Init) : Super(Init)
{
    bReplicates = true;
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PracticeBody"));
    Body->SetupAttachment(GetCapsuleComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FlatAsset(TEXT("/Game/Rendering/M_RangeFlat.M_RangeFlat"));
    FlatMaterial = FlatAsset.Object;
    Body->SetStaticMesh(Cube.Object);
    Body->SetRelativeScale3D(FVector(0.55, 0.55, 1.7));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetOwnerNoSee(true);
}

void ARangeNetPawn::BeginPlay()
{
    Super::BeginPlay();
    if (!IsRunningDedicatedServer() && FlatMaterial && FParse::Param(FCommandLine::Get(), TEXT("RangeFlatRender")))
        SetRangeColor(*Body, FlatMaterial, FColor(247, 126, 48));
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

void ARangeNetPawn::ResetForRound()
{
    Health = Armor = 100;
    PoseHistory.Reset();
    auto* Movement = CastChecked<URangeMovement>(GetCharacterMovement());
    UnCrouch();
    if (bIsCrouched) Movement->UnCrouch();
    Movement->bQuietWalk = false;
    Movement->ResetStamina();
    Movement->StopMovementImmediately();
    Movement->DisableMovement();
    StopJumping();
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    const FRotator Facing = (SpawnPoint(1 - Slot) - SpawnPoint(Slot)).Rotation();
    TeleportTo(SpawnPoint(Slot), Facing);
    if (auto* PC = Cast<ARangeNetController>(GetController()))
    {
        PC->ResetRoundWeapon();
        PC->SetControlRotation(Facing);
        PC->ClientSetRotation(Facing, true);
    }
    ForceNetUpdate();
}

ARangeNetState::ARangeNetState()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Arena")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FlatAsset(TEXT("/Game/Rendering/M_RangeFlat.M_RangeFlat"));
    FlatMaterial = FlatAsset.Object;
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
    AddSurface(TEXT("AttackCover"), FVector(275, 160, 102), FVector(1.2, 1.2, 2.04));
    AddSurface(TEXT("DefenseCover"), FVector(760, -190, 102), FVector(1.3, 1.25, 2.04));
    AddSurface(TEXT("NorthCover"), FVector(665, 460, 100), FVector(2.5, 0.9, 2));
    AddSurface(TEXT("SouthCover"), FVector(320, -470, 100), FVector(2.5, 0.9, 2));
    auto* SiteMark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SiteA"));
    SiteMark->SetupAttachment(GetRootComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Disk(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    SiteMark->SetStaticMesh(Disk.Object);
    SiteMark->SetRelativeLocation(FRangeBomb::Site() + FVector(0, 0, 1));
    SiteMark->SetRelativeScale3D(FVector(4.2, 4.2, 0.02));
    SiteMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ObjectiveMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ObjectiveMarker"));
    ObjectiveMarker->SetupAttachment(GetRootComponent());
    ObjectiveMarker->SetStaticMesh(Cube.Object);
    ObjectiveMarker->SetRelativeScale3D(FVector(0.33, 0.26, 0.13));
    ObjectiveMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ObjectiveMarker->SetVisibility(false);
    ArenaLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("ArenaLight"));
    ArenaLight->SetupAttachment(GetRootComponent());
    ArenaLight->SetRelativeRotation(FRotator(-50, -30, 0));
    ArenaLight->SetIntensity(4);
    ArenaLight->SetCastShadows(false);
}

void ARangeNetState::BeginPlay()
{
    Super::BeginPlay();
    if (IsRunningDedicatedServer() || !FlatMaterial || !FParse::Param(FCommandLine::Get(), TEXT("RangeFlatRender"))) return;
    ArenaLight->SetVisibility(false);
    for (auto* Surface : TInlineComponentArray<UStaticMeshComponent*>(this))
    {
        const FName Name = Surface->GetFName();
        FColor Color(158, 177, 190);
        if (Name == TEXT("SiteA") || Surface == ObjectiveMarker) Color = FColor(232, 183, 77);
        else if (Name == TEXT("Floor")) Color = FColor(103, 119, 131);
        else if (Surface->GetName().EndsWith(TEXT("Cover"))) Color = FColor(75, 96, 114);
        SetRangeColor(*Surface, FlatMaterial, Color);
    }
    UE_LOG(LogTemp, Display, TEXT("Net renderer lighting=flat"));
}

bool ARangeNetState::CheckArenaCover() const
{
    const FVector Start(760, -350, 115), End(760, -55, 115);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility) ||
        !Hit.GetComponent() || Hit.GetComponent()->GetFName() != TEXT("DefenseCover"))
        return false;

    // A capsule behind the cover is reachable only if the wall trace is ignored.
    FRangePose Target;
    Target.Center = FVector(760, -75, 90);
    Target.HalfHeight = 88;
    Target.Radius = 34;
    FVector Impact;
    if (!Target.Intersect(Start, End, Impact) || Target.Intersect(Start, Hit.ImpactPoint, Impact))
        return false;

    const FCollisionShape PlayerShape = FCollisionShape::MakeCapsule(34, 88);
    if (!GetWorld()->SweepSingleByChannel(Hit, FVector(760, -350, 92), FVector(760, -55, 92),
        FQuat::Identity, ECC_Pawn, PlayerShape) || !Hit.GetComponent() || Hit.GetComponent()->GetFName() != TEXT("DefenseCover"))
        return false;
    for (double Lane : {-690., 690.})
    {
        if (GetWorld()->SweepSingleByChannel(Hit, FVector(5, Lane, 92), FVector(1400, Lane, 92),
            FQuat::Identity, ECC_Pawn, PlayerShape))
            return false;
    }
    return true;
}

void ARangeNetState::OnRep_Round()
{
    RefreshObjective();
}

void ARangeNetState::RefreshObjective()
{
    const bool bActive = Round.Phase == ERangeRoundPhase::Live && Round.Bomb.IsPlanted();
    ObjectiveMarker->SetVisibility(bActive);
    if (bActive) ObjectiveMarker->SetWorldLocation(Round.Bomb.Position);
}

void ARangeNetState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARangeNetState, Round);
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
    DrawText(FString::Printf(TEXT("SERVER SHOTS %d    R RELOAD"), PC->ServerShots),
        FLinearColor::White, 40, 60, GEngine->GetMediumFont());
    const float X = Canvas->SizeX * 0.5f;
    const float Y = Canvas->SizeY * 0.5f;
    if (const auto* State = GetWorld()->GetGameState<ARangeNetState>())
    {
        const auto& Round = State->Round;
        if (Round.Phase != ERangeRoundPhase::Sandbox)
        {
            const double Now = State->GetServerWorldTimeSeconds();
            const double Deadline = Round.Phase == ERangeRoundPhase::Live ? Round.CombatDeadline() : Round.Deadline;
            const int32 Seconds = FMath::CeilToInt32(FMath::Max(0., Deadline - Now));
            FString Status;
            switch (Round.Phase)
            {
                case ERangeRoundPhase::Waiting: Status = TEXT("WAITING FOR TWO PLAYERS"); break;
                case ERangeRoundPhase::Freeze: Status = FString::Printf(TEXT("ROUND %d STARTS IN %d"), Round.Number, Seconds); break;
                case ERangeRoundPhase::Live:
                    Status = Round.Bomb.IsPlanted() ? FString::Printf(TEXT("SITE A    C4    %02d:%02d"), Seconds / 60, Seconds % 60) :
                        FString::Printf(TEXT("ROUND %d     %02d:%02d"), Round.Number, Seconds / 60, Seconds % 60);
                    break;
                case ERangeRoundPhase::Result:
                    Status = FString::Printf(TEXT("%s  /  %s  /  NEXT %d"), Round.Winner == PlayerPawn->Slot ? TEXT("WIN") : TEXT("LOSS"),
                        *FString(RangeReasonName(Round.Reason)).ToUpper(), Seconds);
                    break;
                default: break;
            }
            DrawRect(FLinearColor(0.02, 0.03, 0.05, 0.9), X - 158, 24, 316, 66);
            DrawText(Status, FLinearColor::White, X - 142, 35, GEngine->GetMediumFont());
            DrawText(FString::Printf(TEXT("ATTACK %d   /   DEFENSE %d     %s"), Round.AttackWins, Round.DefenseWins,
                PlayerPawn->Slot == 0 ? TEXT("ATTACK") : TEXT("DEFENSE")),
                FLinearColor(0.12, 1, 0.72), X - 142, 60, GEngine->GetMediumFont());
            if (Round.Phase == ERangeRoundPhase::Live)
            {
                FString Hint;
                if (Round.Bomb.ActionSlot == PlayerPawn->Slot)
                    Hint = FString::Printf(TEXT("%s   %.1f s"), Round.Bomb.IsPlanted() ? TEXT("DEFUSING") : TEXT("PLANTING"),
                        FMath::Max(0., Round.Bomb.ActionEnds - Now));
                else if (Round.Bomb.IsPlanted())
                    Hint = PlayerPawn->Slot == 1 ? TEXT("SITE A   HOLD E TO DEFUSE") : TEXT("DEFEND SITE A");
                else
                    Hint = PlayerPawn->Slot == 0 ? TEXT("SITE A   HOLD E TO PLANT") : TEXT("PROTECT SITE A");
                DrawRect(FLinearColor(0.02, 0.03, 0.05, 0.9), X - 158, 95, 316, 31);
                DrawText(Hint, FLinearColor::White, X - 142, 102, GEngine->GetMediumFont());
            }
        }
    }
    DrawRect(FLinearColor(0.12, 1, 0.72), X - 7, Y - 1, 14, 2);
    DrawRect(FLinearColor(0.12, 1, 0.72), X - 1, Y - 7, 2, 14);
}

ARangeNetMode::ARangeNetMode()
{
    PrimaryActorTick.bCanEverTick = true;
    GameStateClass = ARangeNetState::StaticClass();
    DefaultPawnClass = ARangeNetPawn::StaticClass();
    PlayerControllerClass = ARangeNetController::StaticClass();
    HUDClass = ARangeNetHUD::StaticClass();
}

void ARangeNetMode::BeginPlay()
{
    Super::BeginPlay();
    if (FParse::Param(FCommandLine::Get(), TEXT("NetRewindCheck")))
    {
        const bool bCoverOk = GetGameState<ARangeNetState>()->CheckArenaCover();
        UE_LOG(LogTemp, Display, TEXT("Net arena server cover %s"), bCoverOk ? TEXT("PASS") : TEXT("FAIL"));
    }
    bFastRoundCheck = FParse::Param(FCommandLine::Get(), TEXT("NetRoundsCheck")) ||
        FParse::Param(FCommandLine::Get(), TEXT("NetBombCheck"));
    GetGameState<ARangeNetState>()->Round.bDefuseKit = !FParse::Param(FCommandLine::Get(), TEXT("NetNoKit"));
    if (FParse::Param(FCommandLine::Get(), TEXT("NetSandbox")))
        GetGameState<ARangeNetState>()->Round.Phase = ERangeRoundPhase::Sandbox;
}

void ARangeNetMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* State = GetGameState<ARangeNetState>();
    if (!State || State->Round.Phase == ERangeRoundPhase::Sandbox) return;
    auto& Round = State->Round;
    ARangeNetPawn* Players[2] = {};
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
        if (It->GetController() && It->Slot >= 0 && It->Slot < 2) Players[It->Slot] = *It;

    const double Now = State->GetServerWorldTimeSeconds();
    if (!Players[0] || !Players[1])
    {
        if (Round.Phase == ERangeRoundPhase::Waiting) return;
        Round.Phase = ERangeRoundPhase::Waiting;
        Round.Deadline = 0;
        Round.Winner = INDEX_NONE;
        Round.AttackWins = Round.DefenseWins = 0;
        Round.Reason = ERangeRoundReason::None;
        Round.Bomb = {};
        State->RefreshObjective();
        for (auto* Player : Players) if (Player) Player->ResetForRound();
        State->ForceNetUpdate();
        return;
    }

    if (Round.Phase == ERangeRoundPhase::Waiting || (Round.Phase == ERangeRoundPhase::Result && Now >= Round.Deadline))
    {
        ++Round.Number;
        Round.Phase = ERangeRoundPhase::Freeze;
        Round.Winner = INDEX_NONE;
        Round.Reason = ERangeRoundReason::None;
        Round.Bomb = {};
        State->RefreshObjective();
        Round.Deadline = Now + (bFastRoundCheck ? 2.0 : 15.0);
        for (auto* Player : Players) Player->ResetForRound();
        State->ForceNetUpdate();
        UE_LOG(LogTemp, Display, TEXT("Net round freeze round=%d score=%d:%d"), Round.Number, Round.AttackWins, Round.DefenseWins);
    }
    else if (Round.Phase == ERangeRoundPhase::Freeze && Now >= Round.Deadline)
    {
        Round.Phase = ERangeRoundPhase::Live;
        const bool bShortMatchClock = FParse::Param(FCommandLine::Get(), TEXT("NetRoundsCheck"));
        Round.Deadline = Now + (bShortMatchClock ? 6.0 : 1.92 * 60);
        for (auto* Player : Players) Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        State->ForceNetUpdate();
        UE_LOG(LogTemp, Display, TEXT("Net round live round=%d"), Round.Number);
    }
    else if (Round.Phase == ERangeRoundPhase::Live)
    {
        UpdateObjective(Players, Now);
    }
}

void ARangeNetMode::ReportElimination(int32 WinningSlot)
{
    const auto* State = GetGameState<ARangeNetState>();
    if (WinningSlot == 1 && State && State->Round.Bomb.IsPlanted()) return;
    FinishRound(WinningSlot, ERangeRoundReason::Elimination);
}

void ARangeNetMode::FinishRound(int32 WinningSlot, ERangeRoundReason Reason)
{
    auto* State = GetGameState<ARangeNetState>();
    if (!State || State->Round.Phase != ERangeRoundPhase::Live) return;
    auto& Round = State->Round;
    Round.Phase = ERangeRoundPhase::Result;
    Round.Winner = WinningSlot;
    Round.Reason = Reason;
    Round.Bomb.CancelAction();
    Round.Deadline = State->GetServerWorldTimeSeconds() + (bFastRoundCheck ? 1.5 : 5.0);
    if (WinningSlot == 0) ++Round.AttackWins;
    else ++Round.DefenseWins;
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
        It->GetCharacterMovement()->DisableMovement();
    State->RefreshObjective();
    State->ForceNetUpdate();
    UE_LOG(LogTemp, Display, TEXT("Net round result round=%d winner=%d reason=%s score=%d:%d"),
        Round.Number, WinningSlot, RangeReasonName(Reason), Round.AttackWins, Round.DefenseWins);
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
        if (!GetGameState<ARangeNetState>()->Round.AllowsCombat())
            PlayerPawn->GetCharacterMovement()->DisableMovement();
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
        bRoundCheck = FParse::Param(FCommandLine::Get(), TEXT("NetRoundsCheck"));
        bClientBenchmark = bRoundCheck && FParse::Param(FCommandLine::Get(), TEXT("NetClientBenchmark"));
        bBombCheck = FParse::Param(FCommandLine::Get(), TEXT("NetBombCheck"));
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
    if (bBombCheck)
    {
        RunBombCheck(*PlayerPawn);
        return;
    }
    if (bRoundCheck)
    {
        RunRoundCheck(*PlayerPawn);
        return;
    }
    if (bNetworkCheck)
    {
        RunNetworkCheck(*PlayerPawn);
        return;
    }
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (!State || PlayerPawn->Health <= 0) return;

    if (PlayerInput)
    {
        const double Yaw = PlayerInput->GetRawKeyValue(EKeys::MouseX) * 0.05;
        const double Pitch = PlayerInput->GetRawKeyValue(EKeys::MouseY) * 0.05;
        FRotator Aim = GetControlRotation();
        Aim.Yaw = FRotator::NormalizeAxis(Aim.Yaw + Yaw);
        Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch + Pitch), -89., 89.);
        SetControlRotation(Aim);
    }
    if (!State->Round.AllowsCombat()) return;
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
    if (WasInputKeyJustPressed(EKeys::R)) ServerReload(State->Round.Number);
    const bool bUse = IsInputKeyDown(EKeys::E);
    if (bUse != bLastLocalObjective)
    {
        bLastLocalObjective = bUse;
        ServerObjective(bUse, State->Round.Number);
    }
}

void ARangeNetController::ResetRoundWeapon()
{
    Weapon.Reset();
    Ammo = FRangeMagazine::Capacity;
    ServerShots = 0;
    bReloading = false;
    bTriggerHeld = bTriggerPressed = bReloadRequested = false;
    bObjectiveHeld = false;
    PressViewTime = -1;
    ForceNetUpdate();
}

void ARangeNetController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    if (IsLocalController() && bLastLocalTrigger)
    {
        bLastLocalTrigger = false;
        SendTrigger(false);
    }
    if (IsLocalController() && bLastLocalObjective)
    {
        bLastLocalObjective = false;
        if (const auto* State = GetWorld()->GetGameState<ARangeNetState>())
            ServerObjective(false, State->Round.Number);
    }
}

void ARangeNetController::SendTrigger(bool bHeld)
{
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (!State) return;
    double ViewTime = State ? State->GetServerWorldTimeSeconds() - RangeRewind::Interpolation : -1;
    if (bHeld)
        for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
            if (*It != GetPawn() && It->Health > 0 && It->DisplayedPose.Time >= 0)
                ViewTime = It->DisplayedPose.Time;
    ServerTrigger(bHeld, GetControlRotation(), ViewTime, State->Round.Number);
}

void ARangeNetController::ServerTrigger_Implementation(bool bHeld, FRotator Aim, double ViewTime, int32 RoundNumber)
{
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (!State || !State->Round.AllowsCombat() || RoundNumber != State->Round.Number) return;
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

void ARangeNetController::ServerReload_Implementation(int32 RoundNumber)
{
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (State && State->Round.AllowsCombat() && RoundNumber == State->Round.Number)
        bReloadRequested = true;
}

void ARangeNetController::ServerObjective_Implementation(bool bHeld, int32 RoundNumber)
{
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    const auto* PlayerPawn = Cast<ARangeNetPawn>(GetPawn());
    if (State && PlayerPawn && PlayerPawn->Health > 0 &&
        State->Round.Phase == ERangeRoundPhase::Live && RoundNumber == State->Round.Number)
        bObjectiveHeld = bHeld;
}

void ARangeNetController::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    auto* PlayerPawn = Cast<ARangeNetPawn>(GetPawn());
    if (!State || !State->Round.AllowsCombat() || !PlayerPawn || PlayerPawn->Health <= 0 ||
        (State->Round.Phase == ERangeRoundPhase::Live && State->GetServerWorldTimeSeconds() >= State->Round.CombatDeadline()))
    {
        bTriggerHeld = bTriggerPressed = bReloadRequested = false;
        bObjectiveHeld = false;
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
    const bool bUsingObjective = bObjectiveHeld || State->Round.Bomb.ActionSlot == PlayerPawn->Slot;
    if (Weapon.TickTrigger(GetWorld()->GetTimeSeconds(), bTriggerPressed && !bUsingObjective,
        bTriggerHeld && !bUsingObjective, bReloadRequested && !bUsingObjective, bUnusedBurst))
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
        if (auto* Mode = GetWorld()->GetAuthGameMode<ARangeNetMode>())
            Mode->ReportElimination(Shooter.Slot);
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
            ServerTrigger(true, Aim, Seen.Time, 0);
            ServerTrigger(false, Aim, Seen.Time, 0);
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
            ServerReload(0);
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

void ARangeNetController::RunRoundCheck(ARangeNetPawn& PlayerPawn)
{
    if (bCheckReported || PlayerPawn.Slot == INDEX_NONE) return;
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (!State || State->Round.Phase == ERangeRoundPhase::Waiting) return;
    const auto& Round = State->Round;
    const double Now = State->GetServerWorldTimeSeconds();
    if (bClientBenchmark)
    {
        const double FrameTime = FPlatformTime::Seconds();
        if (Round.Phase == ERangeRoundPhase::Live)
        {
            if (LastBenchmarkFrame > 0) BenchmarkFrames.Add((FrameTime - LastBenchmarkFrame) * 1000.0);
            LastBenchmarkFrame = FrameTime;
        }
        else LastBenchmarkFrame = 0;
    }
    if (CheckStarted == 0) CheckStarted = Now;
    ARangeNetPawn* Other = nullptr;
    for (TActorIterator<ARangeNetPawn> It(GetWorld()); It; ++It)
        if (*It != &PlayerPawn && It->Slot != INDEX_NONE) { Other = *It; break; }
    if (!Other) return;

    if (Round.Phase == ERangeRoundPhase::Freeze && Round.Number > LastCheckedReset &&
        PlayerPawn.Health == 100 && PlayerPawn.Armor == 100 && Other->Health == 100 && Other->Armor == 100 &&
        Ammo == FRangeMagazine::Capacity && ServerShots == 0 && !bReloading &&
        FVector::Dist2D(PlayerPawn.GetActorLocation(), SpawnPoint(PlayerPawn.Slot)) < 3)
    {
        LastCheckedReset = Round.Number;
        bCheckFiring = false;
        SendTrigger(true);
        SendTrigger(false);
        UE_LOG(LogTemp, Display, TEXT("Net round client reset slot=%d round=%d"), PlayerPawn.Slot, Round.Number);
        if (Round.Number == 4 && LastCheckedResult == 3 && Round.AttackWins == 1 && Round.DefenseWins == 2)
        {
            if (bClientBenchmark) ReportClientBenchmark();
            UE_LOG(LogTemp, Display, TEXT("Net rounds client PASS slot=%d score=1:2"), PlayerPawn.Slot);
            bCheckReported = true;
        }
    }
    if (Round.Phase == ERangeRoundPhase::Live && Round.Number <= 2 && PlayerPawn.Slot == Round.Number - 1 &&
        LastCheckedReset == Round.Number)
    {
        const FVector AimPoint = Other->GetActorLocation() + FVector(0, 0, 17);
        SetControlRotation((AimPoint - PlayerPawn.GetPawnViewLocation()).Rotation());
        if (!bCheckFiring)
        {
            // A freeze-time trigger cannot consume a bullet before this live input.
            if (ServerShots != 0 || Ammo != FRangeMagazine::Capacity) return;
            SendTrigger(true);
            bCheckFiring = true;
        }
    }
    if (Round.Phase == ERangeRoundPhase::Live && Round.Number == 3)
    {
        const double Remaining = Round.Deadline - Now;
        const double Direction = FMath::Fmod(FMath::Max(0., Remaining), 2.0) > 1.0 ? 1.0 : -1.0;
        PlayerPawn.AddMovementInput(FVector::ForwardVector, Direction);
        bSawLocalRoundMove |= FMath::Abs(PlayerPawn.GetActorLocation().X - SpawnPoint(PlayerPawn.Slot).X) > MoveProofDistance;
        bSawRemoteMove |= FMath::Abs(Other->GetActorLocation().X - SpawnPoint(Other->Slot).X) > MoveProofDistance;
    }
    if (Round.Phase == ERangeRoundPhase::Result && Round.Number == LastCheckedResult + 1 &&
        Round.Number == LastCheckedReset)
    {
        const bool bTimeoutRound = Round.Number == 3;
        const int32 ExpectedWinner = Round.Number == 1 ? 0 : 1;
        const int32 WinnerHP = PlayerPawn.Slot == ExpectedWinner ? PlayerPawn.Health : Other->Health;
        const int32 LoserHP = PlayerPawn.Slot == ExpectedWinner ? Other->Health : PlayerPawn.Health;
        const auto ExpectedReason = bTimeoutRound ? ERangeRoundReason::Time : ERangeRoundReason::Elimination;
        if (Round.Winner == ExpectedWinner && Round.Reason == ExpectedReason && WinnerHP == 100 &&
            LoserHP == (bTimeoutRound ? 100 : 0) &&
            (!bTimeoutRound || (ServerShots == 0 && bSawLocalRoundMove && bSawRemoteMove)))
        {
            LastCheckedResult = Round.Number;
            UE_LOG(LogTemp, Display, TEXT("Net round client result slot=%d round=%d winner=%d score=%d:%d"),
                PlayerPawn.Slot, Round.Number, Round.Winner, Round.AttackWins, Round.DefenseWins);
        }
    }
    if (!bCheckReported && Now - CheckStarted > 27)
    {
        UE_LOG(LogTemp, Error, TEXT("Net rounds client FAIL slot=%d reset=%d result=%d score=%d:%d"),
            PlayerPawn.Slot, LastCheckedReset, LastCheckedResult, Round.AttackWins, Round.DefenseWins);
        bCheckReported = true;
        ConsoleCommand(TEXT("Quit"));
    }
}

void ARangeNetController::ReportClientBenchmark() const
{
    if (BenchmarkFrames.IsEmpty()) return;
    TArray<double> Sorted = BenchmarkFrames;
    Sorted.Sort();
    double ElapsedMs = 0;
    for (double IntervalMs : Sorted) ElapsedMs += IntervalMs;
    const auto Percentile = [&Sorted](double Fraction)
    {
        return Sorted[FMath::CeilToInt32(Fraction * Sorted.Num()) - 1];
    };
    UE_LOG(LogTemp, Display, TEXT("Net client benchmark fps=%.1f p99_ms=%.2f frames=%d p50_ms=%.2f p95_ms=%.2f"),
        1000.0 * Sorted.Num() / ElapsedMs, Percentile(0.99), Sorted.Num(), Percentile(0.50), Percentile(0.95));
}
