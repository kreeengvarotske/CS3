#pragma once

#include "CoreMinimal.h"
#include "RangeObjective.generated.h"

UENUM()
enum class ERangeRoundReason : uint8 { None, Elimination, Time, Detonation, Defusal };

USTRUCT()
struct FRangeBomb
{
    GENERATED_BODY()

    static constexpr double PlantSeconds = 3.0;
    static constexpr double FuseSeconds = 40.0;
    static constexpr double KitSeconds = 5.0;
    static constexpr double DefuseSeconds = 10.0;
    static constexpr double SiteRadius = 210.0;
    static constexpr double UseRadius = 112.0;

    static FVector Site() { return FVector(500, 0, 0); }

    UPROPERTY()
    double FuseEnds = 0;
    UPROPERTY()
    int32 ActionSlot = INDEX_NONE;
    UPROPERTY()
    double ActionEnds = 0;
    UPROPERTY()
    FVector Position = FVector::ZeroVector;

    bool IsPlanted() const { return FuseEnds > 0; }
    void CancelAction() { ActionSlot = INDEX_NONE; ActionEnds = 0; }
};

inline const TCHAR* RangeReasonName(ERangeRoundReason Reason)
{
    switch (Reason)
    {
        case ERangeRoundReason::Elimination: return TEXT("elimination");
        case ERangeRoundReason::Time: return TEXT("time");
        case ERangeRoundReason::Detonation: return TEXT("detonation");
        case ERangeRoundReason::Defusal: return TEXT("defusal");
        default: return TEXT("--");
    }
}
