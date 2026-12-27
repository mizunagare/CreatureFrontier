#include "CreatureCharacter.h"
#include "WorkStation.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/CapsuleComponent.h"
#include "CompanionClearance.h"
#include "CompanionConstructionComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/Controller.h"
#include "CFPlayerCharacter.h"
#include "FarmCropComponent.h"

bool ACreatureCharacter::CanReachWorkSite(const AWorkStation* Site) const
{
    if(!IsValid(Site) || GetDistanceTo(Site)>220) return false;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(FarmApproachSight),false,this);
    return !GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),Site->GetActorLocation()+FVector(0,0,30),ECC_Visibility,Params) || Hit.GetActor()==Site;
}

void ACreatureCharacter::ApproachWorkSite(AWorkStation* Site)
{
    const double Now=GetWorld()->GetTimeSeconds();
    if(Now<NextNavigationUpdate)return;
    auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if(!Nav || !IsValid(Site)){StopNavigation();NextNavigationUpdate=Now+.4;return;}
    if(WorkDetourSite.Get()==Site && Now<WorkDetourExpires && FVector::Dist2D(GetActorLocation(),WorkDetourGoal)>20)
    {
        auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),GetActorLocation(),WorkDetourGoal,this);
        if(FrontierFollowPath::ClearPath(this,Path)){NavigateTo(WorkDetourGoal,15);return;}
    }
    WorkDetourSite.Reset();
    // 设施中心不是站立点；限制垂直投影，避免选择同一水平位置上方的屋顶。
    bool Found=false,CharacterBlocked=false;FVector Best=FVector::ZeroVector;double BestLength=DBL_MAX;
    // 撤单后仍以原制作台为休息点。只绕过静止的主人，不扩大休息时的伙伴互让范围。
    const bool WorkOrRecover=Activity==ECreatureActivity::Work || (Activity==ECreatureActivity::Rest && bResumeWorkAfterRest);
    const bool ReturningToBench=Activity==ECreatureActivity::Rest && Site->RequiredSpecialty==EWorkSpecialty::Crafting &&
        WorkSite==Site && !bResumeWorkAfterRest && Site->CraftRecipeId.IsNone();
    struct FBlockedStand{const ACharacter* Peer;FVector Goal;double Length;};
    TArray<FBlockedStand> BlockedStands;
    for(int32 Index=0;Index<8;++Index)
    {
        const double Angle=Index*PI/4;
        const FVector Candidate=Site->GetActorLocation()+FVector(FMath::Cos(Angle)*170,FMath::Sin(Angle)*170,0);
        FNavLocation Projected;
        if(!Nav->ProjectPointToNavigation(Candidate,Projected,FVector(35,35,80)))continue;
        const FVector Center=Projected.Location+FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        if(FVector::Dist(Center,Site->GetActorLocation())>210)continue;
        FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(FarmStandSight),false,this);
        // 设施旁的导航面不代表角色能站下，尤其不能选择主人正占据的门边位置。
        const auto* Shape=GetCapsuleComponent();
        if(GetWorld()->OverlapBlockingTestByChannel(Center,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Shape->GetScaledCapsuleRadius()-1,Shape->GetScaledCapsuleHalfHeight()-1),Params))
        {
            if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))UE_LOG(LogTemp,Display,TEXT("CF_FARM_APPROACH_REJECT reason=occupied goal=%s"),*Center.ToString());
            continue;
        }
        if(GetWorld()->LineTraceSingleByChannel(Hit,Center,Site->GetActorLocation()+FVector(0,0,30),ECC_Visibility,Params) && Hit.GetActor()!=Site)continue;
        const auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),GetActorLocation(),Projected.Location,this);
        if(!Path || !Path->IsValid() || Path->IsPartial())continue;
        // 最短的静态导航路径仍可能穿过玩家；复用原人物路径检查，不忽略真实碰撞。
        const double Length=Path->GetPathLength();
        if(!FrontierFollowPath::ClearPath(this,Path))
        {
            CharacterBlocked=true;
            if(WorkOrRecover || ReturningToBench)
                for(int32 Segment=1;Segment<Path->PathPoints.Num();++Segment)
                    if(const auto* Body=FrontierFollowPath::Blocker(this,Path->PathPoints[Segment-1],Path->PathPoints[Segment]))
                    {
                        const auto* Peer=Cast<ACreatureCharacter>(Body);
                        // 待复工者回休息点时，也允许绕过空圃旁静止等待的伙伴；不改变双方指派。
                        const bool EmptyFarmWait=Peer && Peer->Activity==ECreatureActivity::Work && IsValid(Peer->WorkSite) && Peer->WorkSite->RequiredSpecialty==EWorkSpecialty::Farming && !Peer->WorkSite->Crop->IsOccupied() && Peer->GetDistanceTo(Peer->WorkSite)<=220;
                        const bool ManualRest=Peer && Peer->Activity==ECreatureActivity::Rest && !Peer->bResumeWorkAfterRest;
                        // 农工用餐后可能与取料工迎面相遇。只有农工主动找侧路，避免同时向同侧绕行。
                        const bool Builder=Activity==ECreatureActivity::Work && Site->RequiredSpecialty==EWorkSpecialty::Farming &&
                            Peer && Peer->Activity==ECreatureActivity::Work && Peer->Construction->GetSite();
                        if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))UE_LOG(LogTemp,Display,TEXT("CF_WORK_PATH_BLOCKER self=%s blocker=%s emptyFarm=%d manualRest=%d builder=%d"),*GetName(),*GetNameSafe(Body),EmptyFarmWait,ManualRest,Builder);
                        // 制作台旁刚完成派工的主人常处于最短路上；仅为静止的本人寻找可安全走通的侧路。
                        if((Activity==ECreatureActivity::Work || ReturningToBench) && (Site->RequiredSpecialty==EWorkSpecialty::Crafting || HasMealRun()) &&
                           Tamer && Body==Tamer->GetPawn() && Body->GetVelocity().Size2D()<10)
                            BlockedStands.Add({Body,Projected.Location,Length});
                        else if(WorkOrRecover && Peer && Peer->Tamer==Tamer && Peer->Disposition==ECreatureDisposition::Tamed && Peer->Health>0 && (Builder || ManualRest || (Activity==ECreatureActivity::Rest && bResumeWorkAfterRest && EmptyFarmWait)) && !Peer->FeedingSite.IsValid() && Peer->GetVelocity().Size2D()<10)
                        {BlockedStands.Add({Peer,Projected.Location,Length});}
                        break;
                    }
            if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))UE_LOG(LogTemp,Display,TEXT("CF_FARM_APPROACH_REJECT reason=character-path goal=%s"),*Center.ToString());
            continue;
        }
        if(Length<BestLength){BestLength=Length;Best=Projected.Location;Found=true;}
    }
    if(HasMealRun())bMealBlocked=!Found;
    else if(Activity==ECreatureActivity::Work && Site->RequiredSpecialty==EWorkSpecialty::Crafting)
        Site->ReportCraftPath(this,Found || CharacterBlocked);
    if(Found)
    {
        if(auto* FarmOwner=Tamer?Cast<ACFPlayerCharacter>(Tamer->GetPawn()):nullptr;FarmOwner)
        {
            if(FarmOwner->Feedback==TEXT("农圃接近通道被角色占用，请让开通路；伙伴保留原工作"))FarmOwner->Feedback=TEXT("农圃通路已恢复，伙伴继续原工作");
            else if(FarmOwner->Feedback==TEXT("制作台通路被占，请侧移让路；伙伴保留委托"))FarmOwner->Feedback=TEXT("制作台通路已恢复，伙伴继续加工");
            else if(FarmOwner->Feedback==TEXT("休息设施通道被角色占用，请让开通路；伙伴保留原指令"))FarmOwner->Feedback=TEXT("休息设施通路已恢复，伙伴继续前往");
        }
        NextFarmBlockHint=0;
        if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))UE_LOG(LogTemp,Display,TEXT("CF_FARM_APPROACH_SELECT goal=%s length=%.1f"),*Best.ToString(),BestLength);
        NavigateTo(Best,15);
    }
    else
    {
        FVector Detour;
        // 最近站位的绕行失败不代表设施所有方向都不可接近；最多复用原八个有效站位。
        BlockedStands.Sort([](const FBlockedStand& A,const FBlockedStand& B){return A.Length<B.Length;});
        for(const auto& Stand:BlockedStands)if(FindFollowPathDetour(Stand.Goal,Stand.Peer,Detour,600,true))
        {
            bMealBlocked=false;
            WorkDetourSite=Site;WorkDetourGoal=Detour;WorkDetourExpires=Now+6;
            if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))UE_LOG(LogTemp,Display,TEXT("CF_WORK_REST_DETOUR actor=%s blocker=%s goal=%s stand=%s"),*GetName(),*GetNameSafe(Stand.Peer),*Detour.ToString(),*Stand.Goal.ToString());
            if(const auto* Worker=Cast<ACreatureCharacter>(Stand.Peer);Worker && Worker->Construction->GetSite() &&
                FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")))
                UE_LOG(LogTemp,Display,TEXT("CF_FARM_CROSSING farmer=%s builder=%s from=%s via=%s"),*PersistentId.ToString(),*Worker->PersistentId.ToString(),*GetActorLocation().ToString(),*Detour.ToString());
            if(FParse::Param(FCommandLine::Get(),TEXT("CFFarmApproachTrace")) && Tamer && Stand.Peer==Tamer->GetPawn())
                UE_LOG(LogTemp,Display,TEXT("CF_CRAFT_OWNER_DETOUR worker=%s goal=%s"),*PersistentId.ToString(),*Detour.ToString());
            NavigateTo(Detour,15);return;
        }
        // 无安全接近通道时保留原指令，让开后按原更新继续。
        auto* FarmOwner=Tamer?Cast<ACFPlayerCharacter>(Tamer->GetPawn()):nullptr;
        if(!HasMealRun() && CharacterBlocked && FarmOwner && Now>=NextFarmBlockHint)
        {FarmOwner->Feedback=Activity==ECreatureActivity::Rest?TEXT("休息设施通道被角色占用，请让开通路；伙伴保留原指令"):Site->RequiredSpecialty==EWorkSpecialty::Crafting?TEXT("制作台通路被占，请侧移让路；伙伴保留委托"):TEXT("农圃接近通道被角色占用，请让开通路；伙伴保留原工作");NextFarmBlockHint=Now+5;}
        StopNavigation();NextNavigationUpdate=Now+(BlockedStands.Num()>0?1:.4);
    }
}
