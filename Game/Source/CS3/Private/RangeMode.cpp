#include "Range.h"
#include "RangeMovement.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"

ARangeMode::ARangeMode()
{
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
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterial* Base = LoadObject<UMaterial>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Ball || !Base)
    {
        Error = TEXT("Range requires Engine BasicShapes");
        return;
    }

    bool bCenterLane = false;
    auto Part = [&](FVector Position, FVector Size, FColor Color, FName Zone = NAME_None)
    {
        AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Position, FRotator::ZeroRotator);
        UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Zone == TEXT("Head") ? Ball : Cube);
        Mesh->SetWorldScale3D(Size / 100.0);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0, Base))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Color));
        }
        if (!Zone.IsNone())
        {
            Actor->Tags.Add(TEXT("Dummy"));
            Actor->Tags.Add(Zone);
            if (bCenterLane)
            {
                Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
                if (Zone == TEXT("Head")) CenterTarget = Actor;
                else Actor->AttachToActor(CenterTarget.Get(), FAttachmentTransformRules::KeepWorldTransform);
            }
        }
    };

    const FColor Floor(95, 109, 119), Wall(162, 175, 179), Steel(48, 65, 81);
    const FColor Amber(255, 166, 42), Paint(216, 226, 218), Orange(250, 76, 25);
    Part({700, 0, -10}, {2300, 1640, 20}, Floor);
    Part({1800, 0, 400}, {40, 1640, 800}, Wall);
    Part({-400, 0, 400}, {40, 1640, 800}, Wall);
    Part({700, 0, 710}, {2240, 1640, 20}, Steel);
    for (int Sign : {-1, 1})
    {
        Part({700, Sign * 810., 350}, {2200, 20, 700}, Wall);
        Part({700, Sign * 794., 110}, {2200, 12, 12}, Amber);
        Part({700, Sign * 86., 0.1}, {2160, 3, 0.2}, Paint);
        for (int X = -300; X < 1800; X += 200)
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
