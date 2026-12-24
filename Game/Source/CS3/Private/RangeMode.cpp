#include "Range.h"
#include "RangeMovement.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "UObject/ConstructorHelpers.h"

void FRangeDummy::SetActive(bool bActive, ERangeGear Gear)
{
    for (const auto& Part : Parts)
    {
        if (!Part.IsValid()) continue;
        Part->SetActorHiddenInGame(!bActive);
        Part->SetActorEnableCollision(bActive);
    }
    Health = bActive ? 100 : 0;
    Armor = bActive && Gear != ERangeGear::None ? 100 : 0;
    RespawnTime = bActive ? 0.f : 1.f;
}

FRangeDamage ARangeMode::HitDummy(const FHitResult& Hit)
{
    AActor* Part = Hit.GetActor();
    if (!Part) return {};
    for (FRangeDummy& Dummy : Dummies)
    {
        if (!Dummy.Health || !Dummy.Parts.Contains(Part)) continue;
        const auto Result = RangeRifle::ResolveHit(Part->Tags.Last(), Hit.Distance, Dummy.Health,
            Dummy.Armor, Gear == ERangeGear::VestHelmet);
        Dummy.Health = Result.RemainingHealth;
        Dummy.Armor = Result.RemainingArmor;
        if (Dummy.Health == 0) Dummy.SetActive(false, Gear);
        return Result;
    }
    return {};
}

void ARangeMode::UpdateDummies(float DeltaTime)
{
    for (FRangeDummy& Dummy : Dummies)
    {
        if (Dummy.Health > 0) continue;
        Dummy.RespawnTime -= DeltaTime;
        if (Dummy.RespawnTime <= 0) Dummy.SetActive(true, Gear);
    }
}

void ARangeMode::ResetDummies()
{
    for (FRangeDummy& Dummy : Dummies) Dummy.SetActive(true, Gear);
}

bool ARangeMode::CheckDummies()
{
    if (Dummies.Num() != 3 || !CenterTarget.IsValid()) return false;
    const FVector Center = CenterTarget->GetActorLocation();
    auto Trace = [&](double Height)
    {
        FHitResult Hit;
        GetWorld()->LineTraceSingleByChannel(Hit, FVector(900, Center.Y, Height),
            FVector(1100, Center.Y, Height), ECC_Visibility);
        return Hit;
    };
    const ERangeGear SavedGear = Gear;
    Gear = ERangeGear::None;
    ResetDummies();
    bool bValid = RangeRifle::CheckDamage();
    bValid &= HitDummy(Trace(115)).RemainingHealth == 65;
    bValid &= HitDummy(Trace(78)).RemainingHealth == 21;
    bValid &= HitDummy(Trace(115)).HealthDamage == 21;
    UpdateDummies(0.5f);
    bValid &= !Trace(160).GetActor() && !Trace(115).GetActor() && Dummies[0].Health == 100 && Dummies[2].Health == 100;
    UpdateDummies(0.5f);
    bValid &= HitDummy(Trace(160)).HealthDamage == 100;
    Gear = ERangeGear::Vest;
    ResetDummies();
    bValid &= HitDummy(Trace(115)).RemainingArmor == 95;
    bValid &= HitDummy(Trace(160)).RemainingArmor == 95;
    Gear = ERangeGear::VestHelmet;
    ResetDummies();
    bValid &= HitDummy(Trace(160)).RemainingArmor == 83;
    UpdateDummies(1.f);
    bValid &= Dummies[1].Armor == 100 && Dummies[1].Health == 100;
    Gear = SavedGear;
    ResetDummies();
    return bValid && Trace(160).GetActor() == CenterTarget.Get();
}

bool ARangeMode::CheckDistanceLane() const
{
    auto CheckTorso = [&](double X)
    {
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(X, 0, 115),
            FVector(1100, 0, 115), ECC_Visibility) ||
            !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("Torso")))
            return 0;
        return RangeRifle::ResolveHit(TEXT("Torso"), Hit.Distance, 100, 100, true).PotentialDamage;
    };
    const int32 Near = CheckTorso(500);
    const int32 Standard = CheckTorso(0);
    const int32 Far = CheckTorso(-3000);
    UE_LOG(LogTemp, Display, TEXT("Distance lane armored torso near=%d standard=%d far=%d"), Near, Standard, Far);
    return Near == 27 && Standard == 27 && Far == 26;
}

ARangeMode::ARangeMode()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BallAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterial> MaterialAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    static ConstructorHelpers::FObjectFinder<UMaterial> FlatAsset(TEXT("/Game/Rendering/M_RangeFlat.M_RangeFlat"));
    Cube = CubeAsset.Object;
    Ball = BallAsset.Object;
    Base = MaterialAsset.Object;
    FlatMaterial = FlatAsset.Object;
    DefaultPawnClass = ARangeCharacter::StaticClass();
    PlayerControllerClass = ARangeController::StaticClass();
    HUDClass = ARangeHUD::StaticClass();
}

void ARangeMode::RestartPlayer(AController* NewPlayer)
{
    RestartPlayerAtTransform(NewPlayer, FTransform(FVector(0, 0, 94)));
}

void ARangeMode::InitGame(const FString& Map, const FString& Options, FString& Error)
{
    Super::InitGame(Map, Options, Error);
    UWorld* World = GetWorld();
    if (!Cube || !Ball || !Base)
    {
        Error = TEXT("Range requires Engine BasicShapes");
        return;
    }

    const bool bBatchArchitecture = FParse::Param(FCommandLine::Get(), TEXT("RangeInstancedMeshes"));
    const bool bFlat = FParse::Param(FCommandLine::Get(), TEXT("RangeFlatRender"));
    if (bFlat && !FlatMaterial)
    {
        Error = TEXT("Range requires M_RangeFlat for flat rendering");
        return;
    }
    UMaterial* SurfaceMaterial = bFlat ? FlatMaterial.Get() : Base.Get();
    UE_LOG(LogTemp, Display, TEXT("Range renderer lighting=%s"), bFlat ? TEXT("flat") : TEXT("standard"));
    AActor* Architecture = bBatchArchitecture ? World->SpawnActor<AActor>() : nullptr;
    TMap<FColor, UInstancedStaticMeshComponent*> Batches;
    int32 ArchitectureParts = 0;
    bool bCenterLane = false;
    auto Part = [&](FVector Position, FVector Size, FColor Color, FName Zone = NAME_None)
    {
        if (Zone.IsNone())
        {
            ++ArchitectureParts;
            if (Architecture)
            {
                auto*& Batch = Batches.FindOrAdd(Color);
                if (!Batch)
                {
                    Batch = NewObject<UInstancedStaticMeshComponent>(Architecture);
                    Architecture->AddInstanceComponent(Batch);
                    if (Architecture->GetRootComponent()) Batch->SetupAttachment(Architecture->GetRootComponent());
                    else Architecture->SetRootComponent(Batch);
                    Batch->SetMobility(EComponentMobility::Static);
                    Batch->SetStaticMesh(Cube);
                    Batch->SetCollisionProfileName(TEXT("BlockAll"));
                    if (auto* Material = Batch->CreateDynamicMaterialInstance(0, SurfaceMaterial))
                        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Color));
                }
                Batch->AddInstance(FTransform(FQuat::Identity, Position, Size / 100.0));
                return;
            }
        }
        AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Position, FRotator::ZeroRotator);
        UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Zone == TEXT("Head") ? Ball : Cube);
        Mesh->SetWorldScale3D(Size / 100.0);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0, SurfaceMaterial))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Color));
        }
        if (!Zone.IsNone())
        {
            Actor->Tags.Add(TEXT("Dummy"));
            Actor->Tags.Add(Zone);
            Dummies.Last().Parts.Add(Actor);
            Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
            if (bCenterLane)
            {
                if (Zone == TEXT("Head")) CenterTarget = Actor;
                else Actor->AttachToActor(CenterTarget.Get(), FAttachmentTransformRules::KeepWorldTransform);
            }
        }
    };

    const FColor Floor(95, 109, 119), Wall(162, 175, 179), Steel(48, 65, 81);
    const FColor Amber(255, 166, 42), Paint(216, 226, 218), Orange(250, 76, 25);
    Part({-800, 0, -10}, {5300, 1640, 20}, Floor);
    Part({1800, 0, 400}, {40, 1640, 800}, Wall);
    Part({-3400, 0, 400}, {40, 1640, 800}, Wall);
    Part({-800, 0, 710}, {5240, 1640, 20}, Steel);
    for (double X : {-3000., 0., 500.})
        Part({X, 0, 0.1}, {5, 144, 0.2}, Paint);
    for (int Sign : {-1, 1})
    {
        Part({-800, Sign * 810., 350}, {5200, 20, 700}, Wall);
        Part({-800, Sign * 794., 110}, {5200, 12, 12}, Amber);
        Part({-800, Sign * 86., 0.1}, {5160, 3, 0.2}, Paint);
        for (int X = -3300; X < 1800; X += 200)
        {
            Part({double(X), Sign * 782., 350}, {18, 30, 700}, Steel);
            Part({double(X), Sign * 115., 0.1}, {5, 35, 0.2}, Amber);
        }
    }
    for (int Y = -800; Y <= 800; Y += 200)
    {
        Part({1774, double(Y), 350}, {16, 8, 700}, Steel);
    }
    Part({1770, 0, 286}, {16, 1600, 12}, Amber);
    Part({1768, 0, 40}, {18, 1600, 80}, Steel);
    for (int Y : {-430, 0, 430})
    {
        double Lane = Y;
        const double Panel = Lane * 1.24;
        Part({1750, Panel, 135}, {20, 186, 270}, Steel);
        Part({1738, Panel, 135}, {6, 166, 250}, Paint);
        Part({1733, Panel, 239}, {6, 70, 9}, Amber);
        bCenterLane = Y == 0;
        Dummies.AddDefaulted();
        const double X = bCenterLane ? 1000 : 1400;
        Part({X, Lane, 160}, {31, 31, 31}, Orange, TEXT("Head"));
        Part({X, Lane, 115}, {28, 46, 60}, Orange, TEXT("Torso"));
        Part({X, Lane, 78}, {28, 40, 14}, Steel, TEXT("Hip"));
        for (int Sign : {-1, 1})
        {
            Part({X, Lane + Sign * 30, 119}, {19, 12, 47}, Orange, TEXT("Arm"));
            Part({X, Lane + Sign * 12, 36}, {20, 16, 72}, Steel, TEXT("Leg"));
        }
    }

    if (Architecture)
        for (const auto& Batch : Batches)
            Batch.Value->RegisterComponent();
    UE_LOG(LogTemp, Display, TEXT("Range architecture parts=%d components=%d"),
        ArchitectureParts, Architecture ? Batches.Num() : ArchitectureParts);
    if (bFlat) return;

    auto Light = [&](FRotator Angle, float Intensity)
    {
        auto* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, Angle);
        auto* Component = Sun->GetLightComponent();
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetWorldRotation(Angle);
        Component->SetCastShadows(false);
        Component->SetIntensity(Intensity);
    };
    Light({-42, 25, 0}, 4.0f);
    Light({-18, -115, 0}, 1.7f);
    Light({45, 165, 0}, 1.2f);
}
