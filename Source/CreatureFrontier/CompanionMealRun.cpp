#include "CreatureCharacter.h"
#include "CFPlayerCharacter.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "CraftingCatalog.h"
#include "EngineUtils.h"
#include "FrontierSaveGame.h"
#include "InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TransportReach.h"
#include "WorkStation.h"

// 只运现货。委托用的食物与施工用的材料分别留在同一库存中，不能靠多次发令透支。
int32 AWorkStation::SpareMeals() const
{
    if(!bPlayerBuilt || !PersistentId.IsValid() || IsActorBeingDestroyed() || RequiredSpecialty!=EWorkSpecialty::Crafting ||
        !IsValid(CraftInventory) || !UInventoryComponent::Validate(CraftInventory->GetStacks()))return 0;
    const int32 Stock=CraftInventory->Count(EFrontierItem::Food);
    if(!bCraftUsesLocalStock || Stock<=0)return Stock;
    const auto* Catalog=UCraftingCatalog::Load();
    const auto* Recipe=Catalog?Catalog->Find(CraftRecipeId):nullptr;
    if(!Recipe || !Catalog->Validate())return 0;
    return FMath::Max(0,Stock-Recipe->Inputs.FindRef(EFrontierItem::Food));
}

bool ACreatureCharacter::BeginMealRun(AWorkStation* Bench,AWorkStation* Trough,ACFPlayerCharacter* Hero)
{
    if(!HasAuthority() || !IsValid(Hero) || Hero->GetWorld()!=GetWorld() || Hero->Health<=0 || !IsValid(Tamer) ||
        Tamer!=Hero->GetController() || !PersistentId.IsValid() || Health<=0 || Disposition!=ECreatureDisposition::Tamed ||
        UGameplayStatics::IsGamePaused(this))return false;
    if(!IsValid(Bench) || Bench!=Hero->GetDeliveryWorkshop() || Bench->GetWorld()!=GetWorld())
    {Hero->Feedback=TEXT("先对有余粮的自建制作台按V，再对食槽按Shift+E");return false;}
    if(!IsValid(Trough) || Trough->GetWorld()!=GetWorld() || Trough->IsActorBeingDestroyed() || !Trough->bPlayerBuilt ||
        Trough->RequiredSpecialty!=EWorkSpecialty::Feeding || !Trough->PersistentId.IsValid() || Hero->TraceFacility()!=Trough)
    {Hero->Feedback=TEXT("瞄准6米内的自建食槽按Shift+E");return false;}
    if(Bench->GetDistanceTo(Trough)>TransportReach::Radius)
    {Hero->Feedback=TEXT("食槽须在所选制作台10米内");return false;}
    const bool Available=(Activity==ECreatureActivity::Follow && !WorkSite) ||
        (Activity==ECreatureActivity::Rest && WorkSite==Bench && !bResumeWorkAfterRest);
    if(!Available || HasMealRun() || GetCraftReturnPost() || GetFieldResource() || Construction->GetSite() ||
        Cargo->HasOrder() || Cargo->Count() || CarriedFood || CarriedSeeds || FeedingSite.IsValid() || Stamina<=0 || Nutrition<=0)
    {Hero->Feedback=TEXT("请单选空手跟随或在该台休息的伙伴\n原任务保留，F召回，Z取回携带物");return false;}
    if(Bench->SpareMeals()<1)
    {Hero->Feedback=TEXT("制作台没有余粮，委托用的食物会留在台内");return false;}
    if(Trough->StoredFood>=30){Hero->Feedback=TEXT("食槽已满，未派送");return false;}
    for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
        if(It->UsesMealStation(Trough) || It->UsesMealStation(Bench))
        {Hero->Feedback=TEXT("已有伙伴去该台取餐或给此槽送餐");return false;}
    WorkSite=Bench;
    MealTrough=Trough;
    bMealBlocked=false;
    StopNavigation();
    NextNavigationUpdate=0;
    SetActivity(ECreatureActivity::Work);
    Hero->Feedback=TEXT("伙伴将从制作台取1份送往食槽\n请留出通路，F召回");
    return true;
}

void ACreatureCharacter::FinishMealRun()
{
    if(!HasMealRun())return;
    MealTrough.Reset();
    WorkSite=nullptr;
    bMealBlocked=false;
    StopNavigation();
    NextNavigationUpdate=0;
    SetActivity(ECreatureActivity::Follow);
}

void ACreatureCharacter::RecoverMeal()
{
    if(!HasAuthority() || !bPackedMeal || CarriedFood!=0)return;
    bPackedMeal=false;
    FinishMealRun();
}

FString ACreatureCharacter::MealStatus() const
{
    if(!HasMealRun())return bPackedMeal?TEXT("携餐1份 | 按Z取回（6米）"):FString();
    if(Activity==ECreatureActivity::Rest)return bPackedMeal?TEXT("携餐休息，恢复后继续送餐"):TEXT("休息后去制作台取餐");
    if(bPackedMeal && MealTrough.IsValid() && MealTrough->StoredFood>=30)return TEXT("食槽满，携餐等待 | O取出腾位");
    if(bMealBlocked)return bPackedMeal?TEXT("携餐1份，通路受阻 | 开门让路"):TEXT("取餐受阻，请开门让路");
    return bPackedMeal?TEXT("携餐1份，正送往食槽"):TEXT("正去制作台取1份食物");
}

bool ACreatureCharacter::TickMealRun(float DeltaSeconds,ACFPlayerCharacter* Hero)
{
    if(!HasMealRun())return false;
    auto* Target=MealTrough.Get();
    if(!IsValid(Target) || Target->IsActorBeingDestroyed() || !IsValid(WorkSite) || WorkSite->IsActorBeingDestroyed() ||
        (bPackedMeal?WorkSite!=Target:WorkSite->GetDistanceTo(Target)>TransportReach::Radius))
    {
        FinishMealRun();
        Hero->Feedback=bPackedMeal?TEXT("食槽失效，餐食仍在伙伴身上 | Z取回"):TEXT("送餐设施失效或超出范围，未取食物");
        return true;
    }
    if(Activity==ECreatureActivity::Rest)
    {
        StopNavigation();
        Stamina=FMath::Min(100.f,Stamina+DeltaSeconds*4);
        if(Stamina>=80 && Nutrition>=20 && Health>=GetMaxHealth()*.8f)SetActivity(ECreatureActivity::Work);
        return true;
    }
    if(Stamina<=0 || Nutrition<=0)
    {
        bResumeWorkAfterRest=true;
        SetActivity(ECreatureActivity::Rest);
        StopNavigation();
        Hero->Feedback=Nutrition<=0?TEXT("送餐伙伴饿了，瞄准按J喂食"):TEXT("送餐伙伴正在休息，恢复后续送");
        return true;
    }
    if(!bPackedMeal && (WorkSite->SpareMeals()<1 || Target->StoredFood>=30))
    {
        FinishMealRun();
        Hero->Feedback=TEXT("台内余粮不足或食槽已满，伙伴空手返回");
        return true;
    }
    if(!CanReachWorkSite(WorkSite))
    {
        if(GetVelocity().SizeSquared2D()>100)Stamina=FMath::Max(0.f,Stamina-DeltaSeconds*1.5f);
        ApproachWorkSite(WorkSite);
        return true;
    }
    StopNavigation();
    bMealBlocked=false;
    NextNavigationUpdate=0;
    if(!bPackedMeal)
    {
        if(CarriedFood || !WorkSite->CraftInventory->Consume(EFrontierItem::Food,1))
        {
            FinishMealRun();
            Hero->Feedback=TEXT("未能取餐，原有物资保留");
            return true;
        }
        bPackedMeal=true;
        CarriedFood=1;
        WorkSite=Target;
        Hero->Feedback=TEXT("已取1份，正送往食槽\n通路受阻请开门，F召回，Z取回");
        return true;
    }
    // 满槽时在原地等空位；不能先扣随身份额，也不再回台重复领餐。
    if(CarriedFood==1 && Target->AdjustFoodStock(1))
    {
        // 最后一份留给附近更饿的伙伴一个觅食窗口。沿用可存档的进食冷却，
        // 不锁食槽、不转移饱食；无人能到达时仍可自行吃饭。
        ACreatureCharacter* Hungry=nullptr;
        if(Target->StoredFood==1 && Nutrition>0 && Nutrition<=40)
            for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
                if(*It!=this && It->Health>0 && It->Tamer==Tamer && It->Disposition==ECreatureDisposition::Tamed &&
                    It->Activity!=ECreatureActivity::Combat && !It->FocusTarget && It->GetDistanceTo(Target)<800 &&
                    (!It->CarriedFood || It->HasPackedMeal()) && It->Nutrition<(Hungry?Hungry->Nutrition:Nutrition))Hungry=*It;
        if(Hungry)AutoFeedCooldown=FMath::Max(AutoFeedCooldown,10.f);
        CarriedFood=0;
        bPackedMeal=false;
        FinishMealRun();
        Hero->Feedback=TEXT("已送入食槽1份，伙伴恢复跟随");
        if(Hungry)Hero->Feedback+=TEXT("\n让更饿的")+Hungry->GetCreatureName()+TEXT("先吃，等候10秒");
    }
    return true;
}

void ACreatureCharacter::WriteMealRun(FCreatureSaveRecord& Record) const
{
    Record.bPackedMeal=bPackedMeal;
    if(!HasMealRun())return;
    auto* Target=MealTrough.Get();
    if(IsValid(Target) && !Target->IsActorBeingDestroyed() && IsValid(WorkSite) && !WorkSite->IsActorBeingDestroyed())
        Record.MealTroughId=Target->PersistentId;
    else
    {
        Record.WorkSiteId.Invalidate();
        Record.WorkSiteName=NAME_None;
        Record.bResumeWorkAfterRest=false;
        Record.Activity=ECreatureActivity::Follow;
    }
}

void ACreatureCharacter::RestoreMealRun(const FCreatureSaveRecord& Record,const TArray<AWorkStation*>& Stations)
{
    bPackedMeal=Record.bPackedMeal;
    MealTrough.Reset();
    if(Record.MealTroughId.IsValid())
        for(auto* Site:Stations)if(Site->PersistentId==Record.MealTroughId){MealTrough=Site;break;}
}

bool ACreatureCharacter::ValidateMealRuns(const UFrontierSaveGame& Save)
{
    TSet<FGuid> Targets,Origins;
    for(const auto& Pet:Save.Creatures)
    {
        const bool Active=Pet.MealTroughId.IsValid();
        if(!Active && !Pet.bPackedMeal)continue;
        if(Save.FormatVersion<40 || !Pet.Id.IsValid() || !Pet.bOwned || Pet.Disposition!=ECreatureDisposition::Tamed ||
            Pet.CarriedFood!=(Pet.bPackedMeal?1:0) || Pet.CarriedSeeds || Pet.FieldResourceId.IsValid() ||
            Pet.ConstructionModuleId.IsValid() || Pet.DeliveryCrateId.IsValid() || Pet.DeliveryWorkshopId.IsValid() ||
            !Pet.PickupRecipe.IsNone() || Pet.PickupLimit || Pet.bReturningCargo)return false;
        for(const auto& Stack:Pet.CargoItems)if(Stack.Value)return false;
        for(const auto& Station:Save.Facilities)
            if(Station.CraftHelperId==Pet.Id || Station.CraftCollectorId==Pet.Id)return false;
        if(!Active)
        {
            if(Pet.Activity==ECreatureActivity::Work || Pet.bResumeWorkAfterRest)return false;
            continue;
        }
        if(Pet.Health<=0 || !Pet.WorkSiteId.IsValid() || Targets.Contains(Pet.MealTroughId) ||
            !((Pet.Activity==ECreatureActivity::Work && !Pet.bResumeWorkAfterRest) ||
              (Pet.Activity==ECreatureActivity::Rest && Pet.bResumeWorkAfterRest)))return false;
        const auto* Trough=Save.Facilities.FindByPredicate([&](const auto& F){return F.Id==Pet.MealTroughId;});
        if(!Trough || Trough->Specialty!=EWorkSpecialty::Feeding)return false;
        Targets.Add(Trough->Id);
        if(Pet.bPackedMeal)
        {
            if(Pet.WorkSiteId!=Trough->Id)return false;
        }
        else
        {
            const auto* Bench=Save.Facilities.FindByPredicate([&](const auto& F){return F.Id==Pet.WorkSiteId;});
            if(!Bench || Bench->Specialty!=EWorkSpecialty::Crafting || Origins.Contains(Bench->Id))return false;
            Origins.Add(Bench->Id);
        }
    }
    return true;
}
