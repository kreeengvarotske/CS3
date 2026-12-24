#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RangeMovement.h"
#include "RangeWeapon.h"
#include "RangeRewind.h"
#include "RangeObjective.h"
#include "RangeNetwork.generated.h"

UENUM()
enum class ERangeRoundPhase : uint8 { Waiting, Freeze, Live, Result, Sandbox };

USTRUCT()
struct FRangeRoundState
{
    GENERATED_BODY()

    UPROPERTY()
    ERangeRoundPhase Phase = ERangeRoundPhase::Waiting;
    UPROPERTY()
    int32 Number = 0;
    UPROPERTY()
    double Deadline = 0;
    UPROPERTY()
    int32 Winner = INDEX_NONE;
    UPROPERTY()
    int32 AttackWins = 0;
    UPROPERTY()
    int32 DefenseWins = 0;
    UPROPERTY()
    ERangeRoundReason Reason = ERangeRoundReason::None;
    UPROPERTY()
    FRangeBomb Bomb;
    UPROPERTY()
    bool bDefuseKit = true;

    bool AllowsCombat() const { return Phase == ERangeRoundPhase::Live || Phase == ERangeRoundPhase::Sandbox; }
    double CombatDeadline() const { return Bomb.IsPlanted() ? Bomb.FuseEnds : Deadline; }
};

UCLASS()
class ARangeNetPawn : public ARangeCharacter
{
    GENERATED_BODY()
public:
    explicit ARangeNetPawn(const FObjectInitializer& Init);
    void BeginPlay() override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Tick(float DeltaSeconds) override;
    bool SamplePose(double Time, FRangePose& Result) const;
    FRangePose CurrentPose() const;
    void ResetForRound();

    UPROPERTY(Replicated)
    int32 Slot = INDEX_NONE;
    UPROPERTY(Replicated)
    int32 Health = 100;
    UPROPERTY(Replicated)
    int32 Armor = 100;
    UPROPERTY(ReplicatedUsing=OnRep_ServerPose)
    FRangePose LastServerPose;
    FRangePose DisplayedPose;

private:
    UFUNCTION()
    void OnRep_ServerPose();
    void StorePose(const FRangePose& Pose);
    TArray<FRangePose> PoseHistory;
    UPROPERTY()
    TObjectPtr<class UStaticMeshComponent> Body;
    UPROPERTY()
    TObjectPtr<class UMaterialInterface> FlatMaterial;
};

UCLASS()
class ARangeNetState : public AGameStateBase
{
    GENERATED_BODY()
public:
    ARangeNetState();
    void BeginPlay() override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(ReplicatedUsing=OnRep_Round)
    FRangeRoundState Round;
    void RefreshObjective();
    bool CheckArenaCover() const;

private:
    UFUNCTION()
    void OnRep_Round();
    UPROPERTY()
    TObjectPtr<class UStaticMeshComponent> ObjectiveMarker;
    UPROPERTY()
    TObjectPtr<class UDirectionalLightComponent> ArenaLight;
    UPROPERTY()
    TObjectPtr<class UMaterialInterface> FlatMaterial;
};

UCLASS()
class ARangeNetHUD : public AHUD
{
    GENERATED_BODY()
public:
    void DrawHUD() override;
};

UCLASS()
class ARangeNetController : public APlayerController
{
    GENERATED_BODY()
public:
    void BeginPlay() override;
    void PlayerTick(float DeltaSeconds) override;
    void FlushPressedKeys() override;
    void Tick(float DeltaSeconds) override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    UPROPERTY(Replicated)
    int32 Ammo = FRangeMagazine::Capacity;
    UPROPERTY(Replicated)
    int32 ServerShots = 0;
    UPROPERTY(Replicated)
    bool bReloading = false;
    void ResetRoundWeapon();
    bool HoldsObjectiveUse() const { return bObjectiveHeld; }

private:
    UFUNCTION(Server, Reliable)
    void ServerTrigger(bool bHeld, FRotator Aim, double ViewTime, int32 RoundNumber);
    UFUNCTION(Server, Reliable)
    void ServerReload(int32 RoundNumber);
    UFUNCTION(Server, Reliable)
    void ServerObjective(bool bHeld, int32 RoundNumber);

    void FireOnServer(ARangeNetPawn& Shooter);
    void RunNetworkCheck(ARangeNetPawn& Pawn);
    void RunRoundCheck(ARangeNetPawn& PlayerPawn);
    void RunBombCheck(ARangeNetPawn& PlayerPawn);
    void SendTrigger(bool bHeld);
    void ReportClientBenchmark() const;

    FRangeWeapon Weapon;
    bool bTriggerHeld = false;
    bool bTriggerPressed = false;
    bool bReloadRequested = false;
    bool bLastLocalTrigger = false;
    bool bNetworkCheck = false;
    bool bSawRemoteMove = false;
    bool bMovementReported = false;
    bool bQuietWalkReported = false;
    bool bCheckReported = false;
    bool bMovingCheck = false;
    bool bRoundCheck = false;
    bool bClientBenchmark = false;
    double LastBenchmarkFrame = 0;
    TArray<double> BenchmarkFrames;
    bool bBombCheck = false;
    bool bObjectiveHeld = false;
    bool bLastLocalObjective = false;
    bool bObjectiveSent = false;
    double ObjectiveCheckStarted = 0;
    bool bCheckFiring = false;
    bool bSawLocalRoundMove = false;
    int32 LastCheckedReset = 0;
    int32 LastCheckedResult = 0;
    FRotator PressAim = FRotator::ZeroRotator;
    double PressViewTime = -1;
    int32 CheckStage = 0;
    double CheckStarted = 0;
};

UCLASS()
class ARangeNetMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARangeNetMode();
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void RestartPlayer(AController* NewPlayer) override;
    void ReportElimination(int32 WinningSlot);

private:
    void FinishRound(int32 WinningSlot, ERangeRoundReason Reason);
    void UpdateObjective(ARangeNetPawn* const* Players, double Now);
    bool bFastRoundCheck = false;
};
