#include "CreatureCharacter.h"
#include "CFPlayerCharacter.h"
#include "BaseBuildingComponent.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "EngineUtils.h"
#include "FrontierSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "StorageInteractionComponent.h"
#include "ResourceNode.h"
#include "TransportReach.h"
#include "WorkStation.h"

namespace
{
    bool IsCraftDuty(ECreatureActivity Activity, bool Resume)
    {
        return Activity==ECreatureActivity::Work || (Activity==ECreatureActivity::Rest && Resume);
    }
}

void ACFPlayerCharacter::CommandCraftRelief()
{
    if (!HasAuthority() || Health<=0 || UGameplayStatics::IsGamePaused(this) || Building->IsActive()) return;
    if (Storage->IsOpen() || IsBackpackOpen()) { CommandWork(); return; }
    if(auto* Node=TraceResource())
    {
        auto* Follower=SelectedCompanion.Get();
        if(!bSingleCompanionMode || !IsCommandTarget(Follower))
        { Feedback=TEXT("先用L单选空手跟随伙伴，再按Shift+E备料\n工地缺料也可单选空圃待命的农工");return; }
        Follower->Cargo->BeginPickup(Node,GetDeliveryWorkshop(),this);
        return;
    }
    if(WarnPickupInView(TraceCreature()))return;
    AWorkStation* Bench=TraceFacility();
    if(IsValid(Bench) && Bench->RequiredSpecialty==EWorkSpecialty::Feeding)
    {
        auto* Runner=SelectedCompanion.Get();
        if(!bSingleCompanionMode || !IsCommandTarget(Runner))
        {Feedback=TEXT("先按V选制作台，L单选一位空手伙伴，再对食槽按Shift+E");return;}
        Runner->BeginMealRun(GetDeliveryWorkshop(),Bench,this);
        return;
    }
    if (!IsValid(Bench) || Bench->RequiredSpecialty!=EWorkSpecialty::Crafting || !Bench->bPlayerBuilt)
    { Feedback=TEXT("帮工需瞄准6米内的自建制作台，原指令未改变"); return; }
    ACreatureCharacter* Pet=SelectedCompanion.Get();
    if (!bSingleCompanionMode || !IsCommandTarget(Pet))
    { Feedback=TEXT("请先对准空闲的运输伙伴按L单选，再瞄准制作台按Shift+E"); return; }
    Pet->BeginCraftRelief(Bench,this);
}

bool ACreatureCharacter::BeginCraftRelief(AWorkStation* Bench, ACFPlayerCharacter* Hero)
{
    if (!HasAuthority() || !IsValid(Hero) || Hero->GetWorld()!=GetWorld() || Hero->Health<=0 ||
        !IsValid(Tamer) || Tamer!=Hero->GetController() || Disposition!=ECreatureDisposition::Tamed || Health<=0 ||
        !PersistentId.IsValid() || !IsValid(Bench) || Bench->IsActorBeingDestroyed() || Bench->GetWorld()!=GetWorld() ||
        !Bench->PersistentId.IsValid() || !Bench->bPlayerBuilt || Bench->RequiredSpecialty!=EWorkSpecialty::Crafting ||
        UGameplayStatics::IsGamePaused(this)) return false;

    if (CraftReturnPost.IsValid()) { Hero->Feedback=TEXT("该伙伴正在帮工，完工或撤单后返岗"); return false; }
    if (!IsWaitingAtTransport() || !WorkSite->bPlayerBuilt || !WorkSite->PersistentId.IsValid() || WorkSite->IsActorBeingDestroyed() ||
        GetFieldResource() || Construction->GetSite() || Cargo->HasOrder() || Cargo->Count() ||
        FeedingSite.IsValid() || Stamina<=0 || Nutrition<=0 || bResumeWorkAfterRest)
    { Hero->Feedback=TEXT("请单选已在自建运输站空手等候的伙伴\n送货、进食和休息时不接帮工"); return false; }
    if (WorkSite->GetDistanceTo(Bench)>TransportReach::Radius)
    { Hero->Feedback=TEXT("制作台超出这位伙伴原运输站的10米范围"); return false; }
    if (!Bench->bCraftUsesLocalStock || Bench->CraftRecipeId.IsNone())
    { Hero->Feedback=TEXT("先在制作台按C选配方，Shift+回车委托一单"); return false; }
    if (UCompanionCargoComponent::Collector(Bench))
    { Hero->Feedback=TEXT("已有伙伴为这张委托备料，请先等它交货或召回");return false; }
    if (!Bench->ReadyCraftRecipe(Hero))
    { Hero->Feedback=TEXT("暂不能帮工：请检查台内原料、产物空间和配方"); return false; }
    for (TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
        if (!It->HasMealRun() && It->WorkSite==Bench && It->Health>0 && IsCraftDuty(It->Activity,It->bResumeWorkAfterRest))
        { Hero->Feedback=TEXT("此台已有工人，未打断原任务"); return false; }

    CraftReturnPost=WorkSite.Get();
    WorkSite=Bench;
    HaulPost.Reset();
    StopNavigation();
    NextNavigationUpdate=0;
    ResetGathering();
    SetActivity(ECreatureActivity::Work);
    Hero->Feedback=TEXT("帮工一单，完工或撤单后回原运输站\nF跟随或重新派工会取消返岗");
    return true;
}

AWorkStation* ACreatureCharacter::GetCraftReturnPost() const
{
    return CraftReturnPost.Get();
}

void ACreatureCharacter::RestoreCraftRelief(AWorkStation* Post)
{
    // 只用于已通过整份存档交叉核验的工人；不重置休息、饱食度或已有工序。
    CraftReturnPost=Post;
}

bool ACreatureCharacter::ResumeTransportAfterCraft()
{
    AWorkStation* Post=CraftReturnPost.Get();
    if (!HasAuthority() || !Post) return false;
    CancelCraftRelief();
    if (Post->IsActorBeingDestroyed() || Post->RequiredSpecialty!=EWorkSpecialty::Transport ||
        !IsValid(WorkSite) || WorkSite->RequiredSpecialty!=EWorkSpecialty::Crafting ||
        Health<=0 || !IsCraftDuty(Activity,bResumeWorkAfterRest)) return false;

    WorkSite=Post;
    HaulPost.Reset();
    StopNavigation();
    NextNavigationUpdate=0;
    ResetGathering();
    // 保持休息续工。正常完工仍在工作态，下一帧由原运输逻辑选择真实目标、走路和取货。
    return true;
}

ACreatureCharacter* AWorkStation::GetCraftHelper() const
{
    if (RequiredSpecialty==EWorkSpecialty::Crafting && bCraftUsesLocalStock)
        for (TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
            if (It->WorkSite==this && It->GetCraftReturnPost()) return *It;
    return nullptr;
}

bool AWorkStation::ValidateCraftReliefs(const UFrontierSaveGame& Save)
{
    TSet<FGuid> Helpers;
    for (const auto& Bench:Save.Facilities)
    {
        if (Bench.CraftRevision!=3) continue;
        if (Save.FormatVersion<39 || !Bench.Id.IsValid() || !ValidateCraft(Bench) ||
            Helpers.Contains(Bench.CraftHelperId)) return false;
        const auto* Post=Save.Facilities.FindByPredicate([&](const auto& Row){return Row.Id==Bench.CraftReturnPostId;});
        if (!Post || Post->Specialty!=EWorkSpecialty::Transport ||
            FVector::Dist(Post->Transform.GetLocation(),Bench.Transform.GetLocation())>TransportReach::Radius) return false;
        bool Found=false;
        for (const auto& Pet:Save.Creatures)
        {
            if (Pet.Id!=Bench.CraftHelperId)
            {
                // 取餐也以制作台为目标，但不占用加工工位；送餐身份另有完整校验。
                if (!Pet.MealTroughId.IsValid() && Pet.WorkSiteId==Bench.Id && Pet.Health>0 && IsCraftDuty(Pet.Activity,Pet.bResumeWorkAfterRest)) return false;
                continue;
            }
            if (Found || Pet.WorkSiteId!=Bench.Id || !Pet.bOwned || Pet.Disposition!=ECreatureDisposition::Tamed ||
                !FMath::IsFinite(Pet.Health) || Pet.Health<=0 || !IsCraftDuty(Pet.Activity,Pet.bResumeWorkAfterRest) ||
                (Pet.Activity==ECreatureActivity::Work && Pet.bResumeWorkAfterRest) ||
                Pet.CarriedFood || Pet.CarriedSeeds || Pet.FieldResourceId.IsValid() || Pet.ConstructionModuleId.IsValid() ||
                !Pet.CargoItems.IsEmpty() || Pet.DeliveryCrateId.IsValid() || Pet.DeliveryWorkshopId.IsValid() || Pet.bReturningCargo) return false;
            Found=true;
        }
        if (!Found) return false;
        Helpers.Add(Bench.CraftHelperId);
    }
    return true;
}
