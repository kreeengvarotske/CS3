#include "Range.h"
#include "RangeMovement.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void ARangeHUD::DrawHUD()
{
    Super::DrawHUD();
    const ARangeController* PC = Cast<ARangeController>(PlayerOwner);
    if (!PC || !Canvas) return;
    const float X = Canvas->SizeX * 0.5f;
    const float Y = Canvas->SizeY * 0.5f;
    const FLinearColor Ink(0.008f, 0.016f, 0.027f, 0.9f);
    const FLinearColor Mint(0.12f, 1.f, 0.72f);
    const FLinearColor Amber(1.f, 0.52f, 0.09f);
    const double Baseline = RangeRifle::Inaccuracy(0, PC->bCrouched);
    const double MotionPenalty = RangeRifle::Inaccuracy(PC->SpeedUnits, PC->bCrouched, PC->bQuietWalk) - Baseline + PC->AirPenalty;
    const float Gap = 7.f + float(85 * (MotionPenalty + PC->Recoil.Penalty));
    for (float Sign : {-1.f, 1.f})
    {
        DrawRect(Ink, X + Sign * Gap - 4, Y - 2, 8, 4);
        DrawRect(Ink, X - 2, Y + Sign * Gap - 4, 4, 8);
        DrawRect(Mint, X + Sign * Gap - 3, Y - 1, 6, 2);
        DrawRect(Mint, X - 1, Y + Sign * Gap - 3, 2, 6);
        if (PC->MarkerTime > 0)
        {
            for (float Side : {-1.f, 1.f})
                DrawLine(X + Side * 9, Y + Sign * 9, X + Side * 15, Y + Sign * 15, Amber, 2);
        }
    }

    UFont* Font = GEngine->GetMediumFont();
    DrawRect(Ink, X - 104, Canvas->SizeY - 103, 208, 34);
    DrawText(FString::Printf(TEXT("%.1f u/s"), PC->SpeedUnits), FLinearColor::White, X - 90, Canvas->SizeY - 94, Font);
    const TCHAR* Stance = PC->bInAir ? TEXT("AIR") : PC->bCrouched ? TEXT("CROUCHED") :
        PC->bQuietWalk ? TEXT("WALK") : MotionPenalty > 0 ? TEXT("MOVING") : TEXT("STEADY");
    DrawText(Stance, MotionPenalty > 0 ? Amber : Mint,
        X + 16, Canvas->SizeY - 94, Font);
    DrawRect(Ink, X - 104, Canvas->SizeY - 137, 208, 30);
    DrawText(FString::Printf(TEXT("STAMINA  %d%%"), FMath::RoundToInt32(100 - PC->StaminaPenalty)),
        PC->StaminaPenalty > 0 ? Amber : Mint, X - 90, Canvas->SizeY - 130, Font);
    const FRangeMagazine& Magazine = PC->GetMagazine();
    const FString Ammo = Magazine.IsReloading() ? FString(TEXT("RELOADING")) :
        FString::Printf(TEXT("%02d / %02d    E RELOAD"), Magazine.Rounds, FRangeMagazine::Capacity);
    DrawRect(Ink, Canvas->SizeX - 268, Canvas->SizeY - 103, 244, 34);
    DrawText(Ammo, Magazine.Rounds > 0 && !Magazine.IsReloading() ? Mint : Amber,
        Canvas->SizeX - 254, Canvas->SizeY - 94, Font);
    DrawRect(Ink, 24, 24, 244, 92);
    DrawRect(Mint, 24, 24, 3, 92);
    DrawText(TEXT("CS3   /   RANGE 01"), Mint, 40, 32, Font, 1.15f);
    DrawText(FString::Printf(TEXT("HITS   %d     /     SHOTS   %d"), PC->Hits, PC->Shots),
        FLinearColor::White, 40, 58, Font);
    const TCHAR* Motion = PC->TargetSpeed == 0 ? TEXT("STATIC") : PC->TargetSpeed == 1 ? TEXT("SLOW") : TEXT("FAST");
    DrawText(FString::Printf(TEXT("T   %s       HEAD   %d"), Motion, PC->HeadHits), Amber, 40, 87, Font);
    if (PC->BurstShots > 0)
    {
        DrawRect(Ink, 24, 122, 244, 75);
        const FString HP = PC->LastHealth >= 0 ? FString::FromInt(PC->LastHealth) : TEXT("--");
        DrawText(FString::Printf(TEXT("DMG %d     HP %s     KOs %d"), PC->BurstDamage, *HP, PC->Eliminations),
            PC->LastHealth == 0 ? Amber : FLinearColor::White, 40, 172, Font);
        DrawText(FString::Printf(TEXT("BURST   %d / %d"), PC->BurstHits, PC->BurstShots),
            FLinearColor::White, 40, 129, Font);
        DrawText(PC->LastZone, PC->LastZone == TEXT("HEAD") ? Amber : FLinearColor::White, 190, 129, Font);
        const FLinearColor Miss(0.32f, 0.38f, 0.43f);
        for (int32 I = 0; I < PC->BurstShots; ++I)
        {
            const uint32 Bit = 1u << I;
            const bool bHead = (PC->HeadMask & Bit) != 0;
            const FLinearColor Color = bHead ? Amber : (PC->HitMask & Bit) ? Mint : Miss;
            DrawRect(Color, 40 + I * 7, bHead ? 149 : 153, 5, bHead ? 12 : 8);
        }
    }
    const float StatsX = Canvas->SizeX - 260;
    DrawRect(Ink, StatsX - 16, 24, 252, 92);
    const FString Rate = PC->DisplayFPS > 0 ? FString::Printf(TEXT("%d FPS"), PC->DisplayFPS) : TEXT("-- FPS");
    DrawText(Rate, Mint, StatsX, 31, Font, 1.35f);
    DrawText(FString::Printf(TEXT("%.2f ms"), PC->FrameMs), FLinearColor::White, StatsX + 124, 35, Font);
    const FString Limit = PC->MaxFPS > 0 ? FString::Printf(TEXT("%.0f"), PC->MaxFPS) : TEXT("OFF");
    const TCHAR* Method = PC->AA == 0 ? TEXT("OFF") : PC->AA == 1 ? TEXT("FXAA") :
        PC->AA == 2 ? TEXT("TAA") : TEXT("OTHER");
    DrawText(TEXT("F6   CAP  ") + Limit, FLinearColor::White, StatsX, 62, Font);
    DrawText(FString::Printf(TEXT("AA  %s"), Method), FLinearColor::White, StatsX + 124, 62, Font);
    DrawText(FString::Printf(TEXT("SENS  %.3f"), PC->Sensitivity), FLinearColor::White, StatsX, 87, Font);
    DrawText(PC->Status.IsEmpty() ? FString(TEXT("K   CAPTURE")) : TEXT("K   ") + PC->Status,
        PC->bRecording ? Amber : Mint, StatsX + 124, 87, Font);
    DrawRect(Ink, 24, Canvas->SizeY - 58, 498, 34);
    DrawText(TEXT("WASD   MOVE      LMB   FIRE      R   RESET      ARROWS   SENS      L/R   FINE"),
        FLinearColor::White, 38, Canvas->SizeY - 49, Font);
    DrawRect(Ink, Canvas->SizeX - 268, Canvas->SizeY - 58, 244, 34);
    DrawText(TEXT("AA     1   OFF      2   FXAA      3   TAA"),
        FLinearColor::White, Canvas->SizeX - 254, Canvas->SizeY - 49, Font);
}
