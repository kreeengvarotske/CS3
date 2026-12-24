#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RangeMovement.h"
#include "RangeWeapon.h"
#include "RangeNetwork.generated.h"

UCLASS()
class ARangeNetPawn : public ARangeCharacter
{
    GENERATED_BODY()
public:
    explicit ARangeNetPawn(const FObjectInitializer& Init);
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    UPROPERTY(Replicated)
    int32 Slot = INDEX_NONE;
    UPROPERTY(Replicated)
    int32 Health = 100;
    UPROPERTY(Replicated)
    int32 Armor = 100;
};

UCLASS()
class ARangeNetState : public AGameStateBase
{
    GENERATED_BODY()
public:
    ARangeNetState();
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

private:
    UFUNCTION(Server, Reliable)
    void ServerTrigger(bool bHeld);
    UFUNCTION(Server, Reliable)
    void ServerReload();

    void FireOnServer(ARangeNetPawn& Shooter);
    void RunNetworkCheck(ARangeNetPawn& Pawn);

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
    int32 CheckStage = 0;
    double CheckStarted = 0;
};

UCLASS()
class ARangeNetMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARangeNetMode();
    void RestartPlayer(AController* NewPlayer) override;
};
