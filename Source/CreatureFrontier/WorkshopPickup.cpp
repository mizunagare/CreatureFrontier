#include "CompanionCargoComponent.h"
#include "CFPlayerCharacter.h"
#include "CompanionConstructionComponent.h"
#include "ConstructionSupply.h"
#include "CreatureCharacter.h"
#include "CraftingCatalog.h"
#include "EngineUtils.h"
#include "FrontierSaveGame.h"
#include "HomeModule.h"
#include "InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "ResearchComponent.h"
#include "ResourceDefinition.h"
#include "ResourceNode.h"
#include "WorkStation.h"

ACreatureCharacter* UCompanionCargoComponent::Collector(const AWorkStation* Workshop)
{
    if(!IsValid(Workshop) || Workshop->RequiredSpecialty!=EWorkSpecialty::Crafting || !Workshop->GetWorld())return nullptr;
    for(TActorIterator<ACreatureCharacter> It(Workshop->GetWorld());It;++It)
        if(It->Cargo->IsPickup() && It->Cargo->GetDestination()==Workshop)return *It;
    return nullptr;
}

namespace
{
    int32 MissingInput(const AWorkStation* Workshop,const AResourceNode* Node,const ACFPlayerCharacter* Hero)
    {
        if(!IsValid(Workshop) || !IsValid(Node) || !IsValid(Hero) || !Workshop->bCraftUsesLocalStock ||
            !Workshop->CraftInventory || !Node->Definition || !Node->Definition->IsValidDefinition())return 0;
        const auto* Catalog=UCraftingCatalog::Load();
        const auto* Recipe=Catalog?Catalog->Find(Workshop->CraftRecipeId):nullptr;
        if(!Recipe || Recipe->Reward!=ERecipeReward::Item || !Recipe->CanCraftAt(Workshop->GetActorLocation()) ||
            !Hero->Research->Has(Recipe->RequiredResearch))return 0;
        const auto Item=Node->Definition->OutputItem;
        return FMath::Max(0,Recipe->Inputs.FindRef(Item)-Workshop->CraftInventory->Count(Item));
    }
}

int32 UCompanionCargoComponent::PickupDemand() const
{
    const auto* Pet=CastChecked<ACreatureCharacter>(GetOwner());
    auto* Bench=Cast<AWorkStation>(GetDestination());
    const auto* Hero=Pet->Tamer?Cast<ACFPlayerCharacter>(Pet->Tamer->GetPawn()):nullptr;
    if(!IsPickup() || !Bench || Bench->CraftRecipeId!=PickupRecipe)return 0;
    if(!PickupSiteId.IsValid())return FMath::Min(PickupLimit,MissingInput(Bench,Pet->GetFieldResource(),Hero));
    const auto Supply=FConstructionSupply::Inspect(Bench);
    const auto Pending=Supply.Demand();
    // 委托优先。若玩家取走了预留材料，本趟不把工地指令自动改成替配方备料。
    if(Supply.OrderShort || Pending.SingleSite!=PickupSiteId)return 0;
    return FMath::Min(PickupLimit,Pending.Shortfall);
}

bool UCompanionCargoComponent::BeginPickup(AResourceNode* Node,AWorkStation* Workshop,ACFPlayerCharacter* Hero)
{
    auto* Pet=CastChecked<ACreatureCharacter>(GetOwner());
    if(!Pet->HasAuthority() || !IsValid(Hero) || Hero->Health<=0 || Hero->GetWorld()!=GetWorld() ||
        !IsValid(Pet->Tamer) || Pet->Tamer!=Hero->GetController() || Pet->Health<=0 || !Pet->PersistentId.IsValid() ||
        Pet->Disposition!=ECreatureDisposition::Tamed || UGameplayStatics::IsGamePaused(this) ||
        !IsValid(Node) || Node->IsActorBeingDestroyed() || !Node->PersistentId.IsValid() ||
        Node->GetWorld()!=GetWorld() || Hero->TraceResource()!=Node || Hero->GetDistanceTo(Node)>300)
    { if(IsValid(Hero))Hero->Feedback=TEXT("靠近3米内，瞄准需要的资源再派工");return false; }
    if(!IsValid(Workshop) || Workshop!=Hero->GetDeliveryWorkshop() || Workshop->GetWorld()!=GetWorld() ||
        !Node->Definition || !Node->Definition->IsValidDefinition() || !Workshop->CraftInventory ||
        (Workshop->bCraftUsesLocalStock && Workshop->CraftRecipeId.IsNone()) ||
        (!Workshop->bCraftUsesLocalStock && !Workshop->CraftRecipeId.IsNone()))
    { Hero->Feedback=TEXT("请先在自建制作台按V选料源，再给配方或工地备料");return false; }
    if(Collector(Workshop) || Workshop->GetCraftHelper())
    { Hero->Feedback=TEXT("这台已有备料或帮工伙伴，未改派");return false; }
    if(Pet->Activity!=ECreatureActivity::Follow || Pet->WorkSite || Pet->GetFieldResource() || Pet->GetCraftReturnPost() ||
        Pet->Construction->GetSite() || Pet->FeedingSite.IsValid() || Pet->bResumeWorkAfterRest ||
        Pet->Stamina<=0 || Pet->Nutrition<=0 || Pet->CarriedSeeds || Pet->CarriedFood || HasOrder() || Count())
    { Hero->Feedback=TEXT("请单选空手跟随的伙伴，原任务未改变");return false; }
    int32 Missing=MissingInput(Workshop,Node,Hero);
    FGuid SiteId;
    if(!Missing && Node->Definition->OutputItem==EFrontierItem::Material)
    {
        const auto Supply=FConstructionSupply::Inspect(Workshop);
        const auto Pending=Supply.Demand();
        if(!Supply.OrderShort && Pending.Shortfall)
        {
            if(!Pending.SingleSite.IsValid())
            {Hero->Feedback=TEXT("这台有多处工地待领料\n请先分开料源，或亲自到台内补料");return false;}
            Missing=Pending.Shortfall;
            SiteId=Pending.SingleSite;
        }
    }
    if(!Missing){ Hero->Feedback=TEXT("这台的配方和工地不缺此资源，未派工");return false; }
    if(Node->Remaining<=0){ Hero->Feedback=TEXT("这里暂时采空了，请换一处");return false; }
    if(!Pet->AssignFieldResource(Node))return false;
    if(!AssignWorkshop(Workshop,Hero))
    { Pet->SetActivity(ECreatureActivity::Follow);Hero->Feedback=TEXT("制作台收货失败，伙伴恢复跟随");return false; }
    PickupLimit=FMath::Min3(Missing,Capacity,Node->Remaining);
    PickupRecipe=Workshop->CraftRecipeId;
    PickupSiteId=SiteId;
    Hero->Feedback=FString::Printf(TEXT("%s：最多%d份%s，交后跟随\nF召回 | Z取回已采资源"),
        SiteId.IsValid()?TEXT("工地补料"):TEXT("单趟备料"),PickupLimit,
        *UCraftingCatalog::ItemName(Node->Definition->OutputItem));
    return true;
}

void UCompanionCargoComponent::EndPickup()
{
    if(!IsPickup())return;
    auto* Pet=CastChecked<ACreatureCharacter>(GetOwner());
    Pet->StopNavigation();
    Pet->bResumeWorkAfterRest=false;
    Pet->SetActivity(ECreatureActivity::Follow);
}

// 在写入前和替换世界前用同一份记录交叉核对。实物仍保存在原有货包和台内库存。
bool UCompanionCargoComponent::ValidatePickups(const UFrontierSaveGame& Save)
{
    TSet<FGuid> Claimed,Workers;
    for(const auto& Pet:Save.Creatures)
    {
        const bool Build=Pet.PickupSiteId.IsValid();
        if(!Pet.PickupLimit && Pet.PickupRecipe.IsNone() && !Build)continue;
        if(Save.FormatVersion<(Build?42:39) || Pet.PickupLimit<=0 || Pet.PickupLimit>Capacity || (!Build && Pet.PickupRecipe.IsNone()) ||
            !Pet.Id.IsValid() || !Pet.DeliveryWorkshopId.IsValid() || !FMath::IsFinite(Pet.Health) ||
            (Pet.Activity==ECreatureActivity::Work && Pet.bResumeWorkAfterRest) ||
            Claimed.Contains(Pet.DeliveryWorkshopId) || Workers.Contains(Pet.Id))return false;
        const auto* Bench=Save.Facilities.FindByPredicate([&](const auto& R){return R.Id==Pet.DeliveryWorkshopId;});
        const auto* Source=Save.ResourceNodes.FindByPredicate([&](const auto& R){return R.Id==Pet.FieldResourceId;});
        if(!Bench || Bench->CraftRevision!=(Build?5:4) || Bench->CraftCollectorId!=Pet.Id || !AWorkStation::ValidateCraft(*Bench) ||
            Bench->CraftRecipe!=Pet.PickupRecipe || !ValidateSnapshot(Pet,nullptr,Bench) ||
            !Source || !Source->Definition.Get() || !Source->Definition.Get()->IsValidDefinition())return false;
        const auto Item=Source->Definition.Get()->OutputItem;
        if(Pet.CargoItems.FindRef(Item)>Pet.PickupLimit)return false;
        if(Build)
        {
            // 工地定义的软引用稍后由房屋事务加载。此处只核对关系，不能拿当前缺口反推下令时的上限。
            const auto* Site=Save.HomeModules.FindByPredicate([&](const auto& R){return R.Id==Pet.PickupSiteId;});
            const auto* Builder=Save.Creatures.FindByPredicate([&](const auto& R){return R.ConstructionModuleId==Pet.PickupSiteId;});
            if(Item!=EFrontierItem::Material || !Site || !Site->bUnderConstruction || !Builder || Builder->Id==Pet.Id ||
                Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Site->ConstructionCrateId!=Bench->Id)return false;
        }
        else
        {
            const auto* Catalog=UCraftingCatalog::Load();
            const auto* Recipe=Catalog?Catalog->Find(Pet.PickupRecipe):nullptr;
            if(!Recipe || Pet.PickupLimit>Recipe->Inputs.FindRef(Item))return false;
        }
        for(const auto& Entry:Pet.CargoItems)if(Entry.Key!=Item && Entry.Value)return false;
        Claimed.Add(Bench->Id);Workers.Add(Pet.Id);
    }
    for(const auto& Bench:Save.Facilities)
        if(Bench.CraftRevision>=4 && !Claimed.Remove(Bench.Id))return false;
    return Claimed.IsEmpty();
}
