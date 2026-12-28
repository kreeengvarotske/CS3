#pragma once

#include "CoreMinimal.h"

// Game-thread observations only. An axis event can contain several hardware samples.
class FRangeInputTimeline
{
public:
    void Axis(bool bX, float Delta, int32 Samples, uint64 EventCycles);
    void SampleRotation();
    void CameraReady();
    void DiscardPending();
    bool Save(const FString& Base, bool bSynthetic) const;

private:
    struct FEntry
    {
        uint64 EventCycles;
        uint64 ReceivedCycles;
        float Delta;
        int32 Samples;
        bool bX;
        uint64 Frame = 0;
        uint64 RotationCycles = 0;
        uint64 CameraCycles = 0;
    };
    TArray<FEntry> Entries;
    int32 NextRotation = 0;
    int32 NextCamera = 0;
    int32 Dropped = 0;
};
