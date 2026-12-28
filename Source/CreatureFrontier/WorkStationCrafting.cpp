#include "WorkStation.h"
#include "CFPlayerCharacter.h"
#include "CreatureCharacter.h"
#include "CompanionCargoComponent.h"
#include "CraftingCatalog.h"
#include "InventoryComponent.h"
#include "ResearchComponent.h"
#include "FrontierSaveGame.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

bool AWorkStation::ValidateCraft(const FFacilitySaveRecord& Record)
{
    if(Record.CraftStockRevision>1 || !UInventoryComponent::Validate(Record.CraftStock) ||
        ((Record.CraftStockRevision==0 || Record.Specialty!=EWorkSpecialty::Crafting) && Record.CraftStock.Num()!=0))return false;
    if(Record.CraftRevision<0 || Record.CraftRevision>6 || !FMath::IsFinite(Record.CraftWork) || Record.CraftWork<0 || Record.CraftWork>RequiredCraftWork)return false;
    if((Record.CraftRevision==6)!=Record.CollectorFarmId.IsValid())return false;
    if((Record.CraftRevision>=4)!=Record.CraftCollectorId.IsValid())return false;
    if((Record.CraftRevision==3)!=Record.CraftHelperId.IsValid() || (Record.CraftRevision==3)!=Record.CraftReturnPostId.IsValid())return false;
    // 给工地补料时允许没有配方；若同时有配方，必须是台内取料的委托。
    const bool Construction=Record.CraftRevision==5 || Record.CraftRevision==6;
    if(Construction && (Record.Specialty!=EWorkSpecialty::Crafting || Record.CraftStockRevision!=1))return false;
    const bool Local=Construction ? !Record.CraftRecipe.IsNone() : Record.CraftRevision>=2;
    if(Record.bCraftUsesLocalStock!=Local || (Local && (Record.CraftStockRevision!=1 || Record.CraftRecipe.IsNone())))return false;
    if(Record.CraftRecipe.IsNone())return Record.CraftWork==0;
    if(Record.CraftRevision<1 || Record.Specialty!=EWorkSpecialty::Crafting)return false;
    const auto* Catalog=UCraftingCatalog::Load();const auto* Recipe=Catalog?Catalog->Find(Record.CraftRecipe):nullptr;
    return Recipe && Catalog->Validate() && Recipe->Reward==ERecipeReward::Item && Recipe->CanCraftAt(Record.Transform.GetLocation());
}

int32 AWorkStation::CraftFoodDemand(ACFPlayerCharacter* Hero) const
{
    // 只补当前合法委托的缺口，不把设施当作无限囤粮仓库；旧背包委托不参与。
    if(IsActorBeingDestroyed() || !bPlayerBuilt || !PersistentId.IsValid() || RequiredSpecialty!=EWorkSpecialty::Crafting || !bCraftUsesLocalStock || CraftRecipeId.IsNone() || !IsValid(Hero) || Hero->GetWorld()!=GetWorld() || Hero->Health<=0 || !IsValid(CraftInventory) || !UInventoryComponent::Validate(CraftInventory->GetStacks()))return 0;
    const auto* Catalog=UCraftingCatalog::Load();const auto* Recipe=Catalog?Catalog->Find(CraftRecipeId):nullptr;
    if(!Recipe || !Catalog->Validate() || Recipe->Reward!=ERecipeReward::Item || !Hero->Research->Has(Recipe->RequiredResearch) || !Recipe->CanCraftAt(GetActorLocation()))return 0;
    return FMath::Max(0,Recipe->Inputs.FindRef(EFrontierItem::Food)-CraftInventory->Count(EFrontierItem::Food));
}

bool AWorkStation::ToggleCraftOrder(ACFPlayerCharacter* Hero,FName Id)
{
    if(!HasAuthority() || IsActorBeingDestroyed() || !bPlayerBuilt || RequiredSpecialty!=EWorkSpecialty::Crafting || !IsValid(Hero) || Hero->GetWorld()!=GetWorld() || Hero->Health<=0 || !Hero->IsBackpackOpen() || UGameplayStatics::IsGamePaused(this) || Hero->GetDistanceTo(this)>300 || Hero->TraceFacility()!=this)return false;
    if(!CraftRecipeId.IsNone())
    {
        auto* Collector=UCompanionCargoComponent::Collector(this);
        if(Collector)Collector->Cargo->EndPickup();
        CraftRecipeId=NAME_None;CraftWork=0;bCraftUsesLocalStock=false;CraftWorker.Reset();StrandedWorker.Reset();
        bool Returned=false;
        for (TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
        {
            if (It->HasMealRun() || It->WorkSite!=this || It->Tamer!=Hero->GetController() || (It->Activity!=ECreatureActivity::Work && !It->bResumeWorkAfterRest)) continue;
            if (It->ResumeTransportAfterCraft()) { Returned=true; continue; }
            It->bResumeWorkAfterRest=false;
            It->SetActivity(ECreatureActivity::Rest);
        }
        Hero->Feedback=Returned?TEXT("已撤单，原料保留，帮工伙伴返回原运输站"):TEXT("已取消加工委托，未消耗原料；设施物资保留");
        if(Collector)Hero->Feedback+=Collector->Cargo->Count()?TEXT("\n已停采，靠近伙伴按Z取回资源"):TEXT("\n已停采，伙伴恢复跟随");
        return true;
    }
    const auto* Catalog=UCraftingCatalog::Load();const auto* Recipe=Catalog?Catalog->Find(Id):nullptr;
    if(!Recipe || !Catalog->Validate() || Recipe->Reward!=ERecipeReward::Item){Hero->Feedback=TEXT("伙伴仅能加工物品，研究和装备请自行制作");return false;}
    if(!Hero->Research->Has(Recipe->RequiredResearch)){Hero->Feedback=TEXT("尚未解锁此加工配方");return false;}
    if(!Recipe->CanCraftAt(GetActorLocation())){Hero->Feedback=TEXT("此配方需要初始基地内的制作设施");return false;}
    if(auto* Collector=UCompanionCargoComponent::Collector(this);Collector && Collector->Cargo->PickupSite().IsValid())
    {Hero->Feedback=TEXT("伙伴正在给工地补料\n等它送达，或单选采集伙伴按F召回");return false;}
    CraftRecipeId=Id;CraftWork=0;bCraftUsesLocalStock=true;CraftWorker.Reset();Hero->Feedback=TEXT("已委托：")+Recipe->DisplayName.ToString()+TEXT("\n台内取料和收货 | 关C后E派工");return true;
}

void AWorkStation::ReportCraftPath(ACreatureCharacter* Pet,bool Reachable)
{
    if(Reachable)
    {
        if(StrandedWorker.Get()==Pet)StrandedWorker.Reset();
        return;
    }
    if(!CraftRecipeId.IsNone() && IsValid(Pet) && Pet->Activity==ECreatureActivity::Work && Pet->WorkSite==this)
    {
        StrandedWorker=Pet;
        LastBlockedAt=GetWorld()->GetTimeSeconds();
    }
}

FString AWorkStation::CraftStatus() const
{
    if(CraftRecipeId.IsNone())
    {
        if(CraftInventory && CraftInventory->Count(EFrontierItem::Food)>0)
            return FString::Printf(TEXT("台内食物 %d | 按C再按E开库存\n上下选食物，退格键取一份\nC选配方，Shift+回车委托"),CraftInventory->Count(EFrontierItem::Food));
        return TEXT("C选配方，Shift+回车委托；C面板内E存取设施物资");
    }
    const auto* Catalog=UCraftingCatalog::Load();const auto* Recipe=Catalog?Catalog->Find(CraftRecipeId):nullptr;
    const FString Title=FString::Printf(TEXT("委托 %s %.1f/8"),Recipe?*Recipe->DisplayName.ToString():TEXT("配方不可用"),CraftWork);
    if(!bCraftUsesLocalStock)return Title+TEXT("\n旧委托：完工扣背包原料，产物入背包");
    if(!Recipe || !CraftInventory)return Title+TEXT("\n请检查委托或设施库存");
    TMap<EFrontierItem,int32> Missing;
    for(const auto& Cost:Recipe->Inputs)
    {
        const int32 Gap=Cost.Value-CraftInventory->Count(Cost.Key);
        if(Gap>0)Missing.Add(Cost.Key,Gap);
    }
    if(!Missing.IsEmpty())return Title+TEXT("\n设施还缺：")+UCraftingCatalog::FormatItems(Missing);
    const int32 Space=UInventoryComponent::StackLimit-CraftInventory->Count(Recipe->Output)+Recipe->Inputs.FindRef(Recipe->Output);
    if(Recipe->OutputAmount>Space)return Title+FString::Printf(TEXT("\n先取出%d份%s，腾出产物空间"),Recipe->OutputAmount-Space,*UCraftingCatalog::ItemName(Recipe->Output));
    if(const auto* Waiting=StrandedWorker.Get(); Waiting && !Waiting->HasMealRun() && Waiting->WorkSite==this && Waiting->Health>0 &&
        Waiting->Activity==ECreatureActivity::Work && GetWorld()->GetTimeSeconds()-LastBlockedAt<1.25)
        return Title+TEXT("\n伙伴暂时到不了，委托保留\n请开门或清理通路");
    return Title+TEXT("\n原料已齐，成品留在设施");
}

const FFrontierRecipe* AWorkStation::ReadyCraftRecipe(ACFPlayerCharacter* Hero) const
{
    if (!IsValid(Hero) || !IsValid(Hero->Research) || CraftRecipeId.IsNone()) return nullptr;
    const auto* Catalog=UCraftingCatalog::Load();const auto* Recipe=Catalog?Catalog->Find(CraftRecipeId):nullptr;
    if(!Recipe || !Catalog->Validate() || Recipe->Reward!=ERecipeReward::Item || !Hero->Research->Has(Recipe->RequiredResearch) || !Recipe->CanCraftAt(GetActorLocation()))return nullptr;
    auto* Stock=bCraftUsesLocalStock?CraftInventory.Get():Hero->Inventory.Get();
    if(!IsValid(Stock) || !UInventoryComponent::Validate(Stock->GetStacks()))return nullptr;
    for(const auto& Cost:Recipe->Inputs)if(Stock->Count(Cost.Key)<Cost.Value)return nullptr;
    if(Recipe->OutputAmount>UInventoryComponent::StackLimit-(Stock->Count(Recipe->Output)-Recipe->Inputs.FindRef(Recipe->Output)))return nullptr;
    return Recipe;
}

bool AWorkStation::WorkCraft(ACreatureCharacter* Pet,ACFPlayerCharacter* Hero,float Amount)
{
    if(!HasAuthority() || IsActorBeingDestroyed() || !bPlayerBuilt || RequiredSpecialty!=EWorkSpecialty::Crafting || CraftRecipeId.IsNone() || !IsValid(Pet) || !IsValid(Hero) || Pet->GetWorld()!=GetWorld() || Hero->GetWorld()!=GetWorld() || Hero->Health<=0 || Pet->Health<=0 || Pet->Disposition!=ECreatureDisposition::Tamed || Pet->Tamer!=Hero->GetController() || Pet->HasMealRun() || Pet->Activity!=ECreatureActivity::Work || Pet->WorkSite!=this || !FMath::IsFinite(Amount) || Amount<=0 || Pet->GetDistanceTo(this)>220 || UGameplayStatics::IsGamePaused(this))return false;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(CraftWorkerSight),false,Pet);
    if(GetWorld()->LineTraceSingleByChannel(Hit,Pet->GetActorLocation(),GetActorLocation()+FVector(0,0,30),ECC_Visibility,Params) && Hit.GetActor()!=this)return false;
    auto* Other=CraftWorker.Get();if(IsValid(Other) && Other!=Pet && !Other->HasMealRun() && Other->Health>0 && Other->Activity==ECreatureActivity::Work && Other->WorkSite==this)return false;
    const auto* Recipe=ReadyCraftRecipe(Hero);
    if(!Recipe)return false;
    auto* Stock=bCraftUsesLocalStock?CraftInventory.Get():Hero->Inventory.Get();
    StrandedWorker.Reset();
    CraftWorker=Pet;CraftWork=FMath::Min(RequiredCraftWork,CraftWork+Amount);
    if(CraftWork>=RequiredCraftWork && Stock->Transact(Recipe->Inputs,{{Recipe->Output,Recipe->OutputAmount}}))
    {
        if(auto* Collector=UCompanionCargoComponent::Collector(this))Collector->Cargo->EndPickup();
        Hero->Feedback=TEXT("伙伴加工完成：")+Recipe->DisplayName.ToString()+(bCraftUsesLocalStock?TEXT("，产物已存入制作设施"):TEXT("，产物已放入背包"));
        Hero->RecordCompanionProduction(Pet,Recipe->Output);Pet->AddExperience(1);CraftRecipeId=NAME_None;CraftWork=0;bCraftUsesLocalStock=false;CraftWorker.Reset();
        if(Pet->ResumeTransportAfterCraft())Hero->Feedback+=TEXT("\n帮工结束，已恢复原运输任务");
        else { Pet->bResumeWorkAfterRest=false;Pet->SetActivity(ECreatureActivity::Rest); }
    }
    return true;
}
