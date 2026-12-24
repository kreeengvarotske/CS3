#include "RangeObjective.h"
#include "RangeNetwork.h"

void ARangeNetMode::UpdateObjective(ARangeNetPawn* const* Players, double Now)
{
    auto* State = GetGameState<ARangeNetState>();
    auto& Round = State->Round;
    auto& Bomb = Round.Bomb;
    const bool bPlanted = Bomb.IsPlanted();
    const int32 Slot = bPlanted ? 1 : 0;
    const ARangeNetPawn& Player = *Players[Slot];
    const auto* Controller = Cast<ARangeNetController>(Player.GetController());
    const double Distance = FVector::Dist2D(Player.GetActorLocation(), bPlanted ? Bomb.Position : FRangeBomb::Site());
    bool bCanUse = Controller && Controller->HoldsObjectiveUse() && Player.Health > 0 &&
        Player.GetCharacterMovement()->IsMovingOnGround() && Player.GetVelocity().Size2D() < 12.0 &&
        Distance <= (bPlanted ? FRangeBomb::UseRadius : FRangeBomb::SiteRadius);
    if (bCanUse && bPlanted)
    {
        const FVector Origin = Player.GetPawnViewLocation();
        const FVector ToBomb = Bomb.Position - Origin;
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(RangeDefuse), false, &Player);
        Params.AddIgnoredActor(Players[0]);
        bCanUse = FVector::DotProduct(Controller->GetControlRotation().Vector(), ToBomb.GetSafeNormal()) >= 0.35 &&
            !GetWorld()->LineTraceSingleByChannel(Hit, Origin, Bomb.Position, ECC_Visibility, Params);
    }

    if (Bomb.ActionSlot != INDEX_NONE && !bCanUse)
    {
        UE_LOG(LogTemp, Display, TEXT("Net bomb cancelled round=%d slot=%d"), Round.Number, Bomb.ActionSlot);
        Bomb.CancelAction();
        State->ForceNetUpdate();
    }

    const double Cutoff = Round.CombatDeadline();
    const bool bActionWonRace = Bomb.ActionSlot == Slot && Bomb.ActionEnds < Cutoff && Now >= Bomb.ActionEnds;
    if (bActionWonRace)
    {
        if (bPlanted)
        {
            FinishRound(1, ERangeRoundReason::Defusal);
            return;
        }
        Bomb.FuseEnds = Bomb.ActionEnds + FRangeBomb::FuseSeconds;
        Bomb.Position = FVector(Player.GetActorLocation().X, Player.GetActorLocation().Y, 8);
        Bomb.CancelAction();
        State->RefreshObjective();
        State->ForceNetUpdate();
        UE_LOG(LogTemp, Display, TEXT("Net bomb planted round=%d fuse=%.0f"), Round.Number, FRangeBomb::FuseSeconds);
        return;
    }
    if (Now >= Cutoff)
    {
        FinishRound(bPlanted ? 0 : 1, bPlanted ? ERangeRoundReason::Detonation : ERangeRoundReason::Time);
        return;
    }
    if (bCanUse && Bomb.ActionSlot == INDEX_NONE)
    {
        const double Duration = !bPlanted ? FRangeBomb::PlantSeconds :
            Round.bDefuseKit ? FRangeBomb::KitSeconds : FRangeBomb::DefuseSeconds;
        Bomb.ActionSlot = Slot;
        Bomb.ActionEnds = Now + Duration;
        State->ForceNetUpdate();
        UE_LOG(LogTemp, Display, TEXT("Net bomb action round=%d slot=%d duration=%.0f"), Round.Number, Slot, Duration);
    }
}
