#include "RangeInputTimeline.h"
#include "Misc/FileHelper.h"

void FRangeInputTimeline::Axis(bool bX, float Delta, int32 Samples, uint64 EventCycles)
{
    if (Delta == 0.f) return;
    // Bound a manual capture even if the device or the viewport sends many events per tick.
    if (Entries.Num() >= 262144)
    {
        ++Dropped;
        return;
    }
    Entries.Add(FEntry{EventCycles, FPlatformTime::Cycles64(), Delta, Samples, bX});
}

void FRangeInputTimeline::SampleRotation()
{
    if (NextRotation == Entries.Num()) return;
    const uint64 Now = FPlatformTime::Cycles64();
    for (; NextRotation < Entries.Num(); ++NextRotation)
    {
        FEntry& Entry = Entries[NextRotation];
        Entry.Frame = GFrameCounter;
        Entry.RotationCycles = Now;
    }
}

void FRangeInputTimeline::CameraReady()
{
    if (NextCamera == NextRotation) return;
    const uint64 Now = FPlatformTime::Cycles64();
    for (; NextCamera < NextRotation; ++NextCamera)
    {
        FEntry& Entry = Entries[NextCamera];
        if (Entry.Frame == GFrameCounter) Entry.CameraCycles = Now;
    }
}

void FRangeInputTimeline::DiscardPending()
{
    // Leave missing timestamps visible instead of attributing old input to a new camera.
    NextRotation = NextCamera = Entries.Num();
}

bool FRangeInputTimeline::Save(const FString& Base, bool bSynthetic) const
{
    FString Csv(TEXT("Sequence,Source,Axis,Delta,Samples,Frame,EventCycles,ReceivedCycles,RotationCycles,CameraCycles,CyclesPerSecond\n"));
    const double Frequency = 1.0 / FPlatformTime::GetSecondsPerCycle64();
    const TCHAR* Source = bSynthetic ? TEXT("Synthetic") : TEXT("Controller");
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        const FEntry& Entry = Entries[Index];
        Csv += FString::Printf(TEXT("%d,%s,%s,%.8f,%d,%llu,%llu,%llu,%llu,%llu,%.0f\n"),
            Index + 1, Source, Entry.bX ? TEXT("X") : TEXT("Y"), Entry.Delta, Entry.Samples,
            Entry.Frame, Entry.EventCycles, Entry.ReceivedCycles, Entry.RotationCycles, Entry.CameraCycles, Frequency);
    }
    UE_LOG(LogTemp, Display, TEXT("Range input timeline events=%d dropped=%d"), Entries.Num(), Dropped);
    return FFileHelper::SaveStringToFile(Csv, *(Base + TEXT("-input.csv"))) && Dropped == 0;
}
