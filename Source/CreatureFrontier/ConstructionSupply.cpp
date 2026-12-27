#include "ConstructionSupply.h"
#include "CraftingCatalog.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "CreatureCharacter.h"
#include "EngineUtils.h"
#include "FrontierSaveGame.h"
#include "HomeModule.h"
#include "InventoryComponent.h"
#include "WorkStation.h"

int32 FConstructionSupply::Available() const
{
    return Inventory?FMath::Max(0,Inventory->Count(EFrontierItem::Material)-Reserved):0;
}

FWorkshopDemand FConstructionSupply::Demand() const
{
    FWorkshopDemand Result;
    if(Kind!=WorkshopKind || !IsValid(Actor) || !Inventory || OrderShort<0)return Result;
    for(TActorIterator<ACreatureCharacter> It(Actor->GetWorld());It;++It)
    {
        const auto* Site=It->Construction->GetSite();
        if(!Site || Site->ConstructionSourceKind!=WorkshopKind || Site->ConstructionCrateId!=Id ||
            !Site->Definition || !Site->StorageInventory)continue;
        ++Result.Assigned;
        const int32 Cargo=It->CargoInventory->Count(EFrontierItem::Material);
        Result.Transit+=Cargo;
        const int32 Need=Site->Definition->MaterialCost-Site->StorageInventory->Count(EFrontierItem::Material)-Cargo;
        if(Need<=0)continue;
        ++Result.Waiting;
        Result.SingleSite=Site->PersistentId;
        Result.Unfilled+=Need;
    }
    if(Result.Waiting!=1)Result.SingleSite.Invalidate();
    Result.Shortfall=FMath::Max(0,Result.Unfilled-Available());
    return Result;
}

FString FConstructionSupply::WorkshopHint() const
{
    if(Kind!=WorkshopKind || !IsValid(Actor) || !Inventory)return {};
    const int32 Stock=Available();
    if(OrderShort<0)return TEXT("材料：委托配方不可用，暂停供料");
    const FString Counts=OrderShort?FString::Printf(TEXT("材料：委托留%d（缺%d） | 施工可用%d"),Reserved,OrderShort,Stock):
        FString::Printf(TEXT("材料：委托留%d | 施工可用%d"),Reserved,Stock);
    const auto Pending=Demand();
    if(!Pending.Assigned)return Counts;
    FString Need=Pending.Transit || Pending.Unfilled?TEXT("待交料"):TEXT("已交齐");
    if(Pending.Shortfall)
        Need=OrderShort?FString::Printf(TEXT("共需补%d"),Pending.Shortfall+OrderShort):FString::Printf(TEXT("需补%d"),Pending.Shortfall);
    return Counts+FString::Printf(TEXT(" | 在途%d | %s"),Pending.Transit,*Need);
}

FConstructionSupply FConstructionSupply::Inspect(AActor* Candidate)
{
    if(!IsValid(Candidate) || Candidate->IsActorBeingDestroyed())return {};
    if(auto* Box=Cast<AHomeModule>(Candidate))
    {
        if(Box->bStaged || Box->bPreview || Box->bUnderConstruction || !Box->PersistentId.IsValid() ||
            Box->GetKind()!=EHomeModuleKind::Storage || !IsValid(Box->StorageInventory))return {};
        return {Box,Box->StorageInventory.Get(),Box->PersistentId,CrateKind,0};
    }
    auto* Bench=Cast<AWorkStation>(Candidate);
    if(!Bench || !Bench->bPlayerBuilt || !Bench->PersistentId.IsValid() ||
        Bench->RequiredSpecialty!=EWorkSpecialty::Crafting || !IsValid(Bench->CraftInventory))return {};

    int32 Held=0,Short=0;
    if(Bench->bCraftUsesLocalStock)
    {
        const auto* Catalog=UCraftingCatalog::Load();
        const auto* Recipe=Catalog?Catalog->Find(Bench->CraftRecipeId):nullptr;
        // 即使另一种原料暂缺，也不能动用本单已经备好的材料。找不到配方时不允许出料。
        const int32 Stock=Bench->CraftInventory->Count(EFrontierItem::Material);
        const int32 Cost=Recipe?Recipe->Inputs.FindRef(EFrontierItem::Material):Stock;
        Held=FMath::Clamp(Cost,0,Stock);
        Short=Recipe?Cost-Held:-1;
    }
    return {Bench,Bench->CraftInventory.Get(),Bench->PersistentId,WorkshopKind,Held,Short};
}

FConstructionSupply FConstructionSupply::Resolve(const AHomeModule& Site)
{
    if(!Site.bUnderConstruction || !Site.ConstructionCrateId.IsValid())return {};
    if(Site.ConstructionSourceKind==WorkshopKind)
    {
        for(TActorIterator<AWorkStation> It(Site.GetWorld());It;++It)
            if(It->PersistentId==Site.ConstructionCrateId)return Inspect(*It);
    }
    else if(Site.ConstructionSourceKind==CrateKind)
    {
        for(TActorIterator<AHomeModule> It(Site.GetWorld());It;++It)
            if(It->PersistentId==Site.ConstructionCrateId && !It->bStaged && !It->bPreview)return Inspect(*It);
    }
    return {};
}

bool FConstructionSupply::ValidSources(const UFrontierSaveGame& Save)
{
    // 写入与读取先核对同一份任务快照，不能等到下次进入世界才发现双重派工或超载。
    TSet<FGuid> Workers;
    for(const auto& Pet:Save.Creatures)
    {
        if(!Pet.ConstructionModuleId.IsValid())continue;
        const auto* Site=Save.HomeModules.FindByPredicate([&](const auto& R){return R.Id==Pet.ConstructionModuleId;});
        if(Save.FormatVersion<35 || !Site || !Site->bUnderConstruction || !Site->Definition.Get() ||
            Workers.Contains(Site->Id) || !Pet.bOwned || Pet.Disposition!=ECreatureDisposition::Tamed ||
            !FMath::IsFinite(Pet.Health) || Pet.Health<=0 || Pet.WorkSiteId.IsValid() || !Pet.WorkSiteName.IsNone() ||
            Pet.FieldResourceId.IsValid() || Pet.CarriedFood || Pet.CarriedSeeds ||
            (Pet.Activity!=ECreatureActivity::Work && !(Pet.Activity==ECreatureActivity::Rest && Pet.bResumeWorkAfterRest)) ||
            !UCompanionCargoComponent::ValidateSnapshot(Pet,nullptr) || !UInventoryComponent::Validate(Site->StoredItems))return false;
        for(const auto& Item:Pet.CargoItems)if(Item.Key!=EFrontierItem::Material)return false;
        const int32 Deposited=Site->StoredItems.FindRef(EFrontierItem::Material);
        if(Deposited+Pet.CargoItems.FindRef(EFrontierItem::Material)>Site->Definition.Get()->MaterialCost)return false;
        Workers.Add(Site->Id);
    }
    for(const auto& Pet:Save.Creatures)
    {
        if(!Pet.PickupSiteId.IsValid())continue;
        const auto* Target=Save.HomeModules.FindByPredicate([&](const auto& R){return R.Id==Pet.PickupSiteId;});
        if(!Target || !Workers.Contains(Target->Id) || !Target->Definition.Get() ||
            Pet.PickupLimit>Target->Definition.Get()->MaterialCost)return false;
    }
    for(const auto& Site:Save.HomeModules)
    {
        // 在写盘前也检查改建的原件、门扇状态和实缴物资，不能生成下一次无法读取的任务。
        if(!Site.ConstructionOriginalDefinition.IsNull() && (!HomeLayout::IsCanonical(Site) ||
            (Site.Definition.Get()->Kind==EHomeModuleKind::Door && Save.FormatVersion<41)))return false;
        const auto Id=Site.ConstructionCrateId;
        if(!Id.IsValid())
        {
            if(Site.ConstructionSourceKind!=CrateKind)return false;
            continue;
        }
        if(!Site.bUnderConstruction || Save.FormatVersion<35)return false;
        const auto* Module=Save.HomeModules.FindByPredicate([&](const auto& R){return R.Id==Id;});
        if(Site.ConstructionSourceKind==CrateKind)
        {
            if(!Module || Module->bUnderConstruction || !Module->Definition.Get() ||
                Module->Definition.Get()->Kind!=EHomeModuleKind::Storage)return false;
            continue;
        }
        // 同号房屋会让旧版将新料源误认成箱子。只允许唯一的自建制作设施和当前工人。
        if(Site.ConstructionSourceKind!=WorkshopKind || Module || Save.FormatVersion<39)return false;
        int32 Found=0;
        for(const auto& Station:Save.Facilities)
            if(Station.Id==Id)
            {
                if(Station.Specialty!=EWorkSpecialty::Crafting || Station.CraftStockRevision!=1)return false;
                ++Found;
            }
        if(Found!=1 || !Workers.Contains(Site.Id))return false;
    }
    return true;
}
