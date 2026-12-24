#include "RangeNetwork.h"
#include "EngineUtils.h"

void ARangeNetController::RunBombCheck(ARangeNetPawn& PlayerPawn)
{
    const auto* State = GetWorld()->GetGameState<ARangeNetState>();
    if (bCheckReported || !State || PlayerPawn.Slot == INDEX_NONE ||
        State->Round.Phase == ERangeRoundPhase::Waiting)
        return;
    const auto& Round = State->Round;
    const auto& Bomb = Round.Bomb;
    const double Now = State->GetServerWorldTimeSeconds();
    if (CheckStarted == 0)
    {
        CheckStarted = Now;
        if (!State->CheckArenaCover())
        {
            UE_LOG(LogTemp, Error, TEXT("Net arena client cover FAIL slot=%d"), PlayerPawn.Slot);
            bCheckReported = true;
            ConsoleCommand(TEXT("Quit"));
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("Net arena client cover PASS slot=%d"), PlayerPawn.Slot);
    }
    if (Round.Phase == ERangeRoundPhase::Freeze && Round.Number > LastCheckedReset &&
        PlayerPawn.Health == 100 && PlayerPawn.Armor == 100 && Ammo == FRangeMagazine::Capacity &&
        !Bomb.IsPlanted() && Bomb.ActionSlot == INDEX_NONE)
    {
        LastCheckedReset = Round.Number;
        CheckStage = 0;
        bObjectiveSent = false;
        if (Round.Number == 3 && LastCheckedResult == 2 && Round.AttackWins == 1 && Round.DefenseWins == 1)
        {
            UE_LOG(LogTemp, Display, TEXT("Net bomb client PASS slot=%d score=1:1 reset=1"), PlayerPawn.Slot);
            bCheckReported = true;
        }
    }

    auto Approach = [&](FVector Goal)
    {
        const FVector Delta = Goal - PlayerPawn.GetActorLocation();
        if (Delta.Size2D() > 25)
        {
            PlayerPawn.AddMovementInput(Delta.GetSafeNormal2D());
            return false;
        }
        return PlayerPawn.GetVelocity().Size2D() < 12;
    };

    if (Round.Phase == ERangeRoundPhase::Live && Round.Number <= 2 && Round.Number == LastCheckedReset)
    {
        if (PlayerPawn.Slot == 0 && !Bomb.IsPlanted() && !bObjectiveSent &&
            Approach(FRangeBomb::Site() + FVector(-35, -60, 0)))
        {
            ServerObjective(true, Round.Number);
            bObjectiveSent = true;
        }
        else if (PlayerPawn.Slot == 1 && Round.Number == 2 && Bomb.IsPlanted())
        {
            SetControlRotation((Bomb.Position - PlayerPawn.GetPawnViewLocation()).Rotation());
            if (CheckStage == 0 && Approach(Bomb.Position + FVector(80, 35, 0)))
            {
                ServerObjective(true, Round.Number);
                CheckStage = 1;
            }
            if (CheckStage == 1 && Bomb.ActionSlot == 1)
            {
                ObjectiveCheckStarted = Now;
                CheckStage = 2;
            }
            if (CheckStage == 2 && Now - ObjectiveCheckStarted > 0.6)
            {
                ServerObjective(false, Round.Number);
                CheckStage = 3;
            }
            if (CheckStage == 3 && Bomb.ActionSlot == INDEX_NONE)
            {
                ServerObjective(true, Round.Number);
                CheckStage = 4;
            }
        }
    }

    if (Round.Phase == ERangeRoundPhase::Result && Round.Number == LastCheckedResult + 1 &&
        Round.Number == LastCheckedReset && PlayerPawn.Health == 100 && ServerShots == 0)
    {
        const auto Expected = Round.Number == 1 ? ERangeRoundReason::Detonation : ERangeRoundReason::Defusal;
        if (Round.Reason == Expected && Round.Winner == Round.Number - 1 && Bomb.IsPlanted())
        {
            LastCheckedResult = Round.Number;
            UE_LOG(LogTemp, Display, TEXT("Net bomb client result slot=%d round=%d reason=%s score=%d:%d"),
                PlayerPawn.Slot, Round.Number, RangeReasonName(Round.Reason), Round.AttackWins, Round.DefenseWins);
        }
    }
    if (!bCheckReported && Now - CheckStarted > 90)
    {
        UE_LOG(LogTemp, Error, TEXT("Net bomb client FAIL slot=%d round=%d phase=%d action=%d last_result=%d"),
            PlayerPawn.Slot, Round.Number, int32(Round.Phase), Bomb.ActionSlot, LastCheckedResult);
        bCheckReported = true;
        ConsoleCommand(TEXT("Quit"));
    }
}
