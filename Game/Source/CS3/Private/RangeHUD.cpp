#include "Range.h"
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
    for (float Sign : {-1.f, 1.f})
    {
        DrawRect(Ink, X + Sign * 7 - 4, Y - 2, 8, 4);
        DrawRect(Ink, X - 2, Y + Sign * 7 - 4, 4, 8);
        DrawRect(Mint, X + Sign * 7 - 3, Y - 1, 6, 2);
        DrawRect(Mint, X - 1, Y + Sign * 7 - 3, 2, 6);
        if (PC->MarkerTime > 0)
        {
            for (float Side : {-1.f, 1.f})
                DrawLine(X + Side * 9, Y + Sign * 9, X + Side * 15, Y + Sign * 15, Amber, 2);
        }
    }

    UFont* Font = GEngine->GetMediumFont();
    DrawRect(Ink, 24, 24, 244, 62);
    DrawRect(Mint, 24, 24, 3, 62);
    DrawText(TEXT("CS3   /   RANGE 01"), Mint, 40, 32, Font, 1.15f);
    DrawText(FString::Printf(TEXT("HITS   %d     /     SHOTS   %d"), PC->Hits, PC->Shots),
        FLinearColor::White, 40, 58, Font);
    DrawRect(Ink, Canvas->SizeX - 240, 24, 216, 86);
    DrawText(FString::Printf(TEXT("%.2f ms     SENS  %.3f"), PC->FrameMs, PC->Sensitivity),
        FLinearColor::White, Canvas->SizeX - 225, 34, Font);
    const FString Limit = PC->MaxFPS > 0 ? FString::Printf(TEXT("%.0f"), PC->MaxFPS) : TEXT("OFF");
    const TCHAR* Method = PC->AA == 0 ? TEXT("OFF") : PC->AA == 1 ? TEXT("FXAA") :
        PC->AA == 2 ? TEXT("TAA") : TEXT("OTHER");
    DrawText(FString::Printf(TEXT("F6   CAP  %s      AA  %s"), *Limit, Method), FLinearColor::White,
        Canvas->SizeX - 225, 58, Font);
    DrawText(TEXT("K   CAPTURE    ") + PC->Status, PC->bRecording ? Amber : Mint,
        Canvas->SizeX - 225, 82, Font);
    DrawRect(Ink, 24, Canvas->SizeY - 58, 498, 34);
    DrawText(TEXT("WASD   MOVE      LMB   FIRE      R   RESET      ARROWS   SENS      L/R   FINE"),
        FLinearColor::White, 38, Canvas->SizeY - 49, Font);
    DrawRect(Ink, Canvas->SizeX - 268, Canvas->SizeY - 58, 244, 34);
    DrawText(TEXT("AA     1   OFF      2   FXAA      3   TAA"),
        FLinearColor::White, Canvas->SizeX - 254, Canvas->SizeY - 49, Font);
}
