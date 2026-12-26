#include "HomeScenario.h"
#include "JourneyMovementQA.h"
#include "CreatureDefinition.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "FrontierSaveGame.h"
#include "HomeModule.h"
#include "InventoryComponent.h"
#include "PlayerGatheringComponent.h"
#include "ResourceDefinition.h"
#include "ResourceNode.h"
#include "StorageInteractionComponent.h"
#include "WorkStation.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"

namespace
{
// 复用加工完成现场，绝不重置已采过的资源。采集和施工两段都按存档身份核对原屋与伙伴。
struct FWorkshopExpansion : FJourneyMovementQA
{
    static constexpr auto Material=EFrontierItem::Material;
    TWeakObjectPtr<AWorkStation> Craft,Farm;
    TWeakObjectPtr<ACreatureCharacter> Farmer;
    TWeakObjectPtr<AHomeModule> Crate;
    TWeakObjectPtr<AResourceNode> Brush,Stone;
    FGuid FarmerId,CraftId,FarmId,CrateId;
    TArray<FHomeModuleRecord> House;
    TMap<EFrontierItem,int32> Bag,Workshop;
    TMap<FGuid,int32> OtherResources;
    FVector LastFarmer,VelocityFarmer;
    float InitialHealth=0;
    int32 InitialBrush=0,InitialStone=0;
    bool Withdrawn=false,Deposited=false;

    bool Finish(bool Pass,const TCHAR* Reason)
    {
        if(Input.IsValid())Input->Direction=FVector::ZeroVector;
        CFInputQA::Release(Hero,EKeys::M);
        CFInputQA::Release(Hero,EKeys::LeftShift);
        const FString Feedback=Hero->Feedback;
        if(!Pass)Hero->SaveProgress(TEXT("WorkshopExpansionBlocked"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_SUPPLY %s reason=%s phase=%d hero=%s worker=%s feedback=%s"),
            Pass?TEXT("PASS"):TEXT("FAIL"),Reason,Phase,*Hero->GetActorLocation().ToString(),
            Pet.IsValid()?*Pet->GetActorLocation().ToString():TEXT("none"),*Feedback);
        FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);
        return false;
    }

    bool Bind()
    {
        Pet.Reset();Farmer.Reset();Craft.Reset();Farm.Reset();Crate.Reset();Brush.Reset();Stone.Reset();
        int32 Owned=0;
        for(TActorIterator<ACreatureCharacter> It(World);It;++It)if(It->Tamer==Hero->GetController())
        {
            ++Owned;
            if(It->PersistentId==PetId)Pet=*It;
            if(It->PersistentId==FarmerId)Farmer=*It;
        }
        for(TActorIterator<AWorkStation> It(World);It;++It)if(It->bPlayerBuilt)
        {
            if(It->PersistentId==CraftId && It->RequiredSpecialty==EWorkSpecialty::Crafting)Craft=*It;
            if(It->PersistentId==FarmId && It->RequiredSpecialty==EWorkSpecialty::Farming)Farm=*It;
        }
        for(TActorIterator<AHomeModule> It(World);It;++It)
            if(!It->bPreview && !It->bStaged && It->GetKind()==EHomeModuleKind::Storage && It->PersistentId==CrateId)Crate=*It;
        for(TActorIterator<AResourceNode> It(World);It;++It)
        {
            if(It->PersistentId==FGuid(0xCF170000,0,0,1))Brush=*It;
            if(It->PersistentId==FGuid(0xCF170000,0,0,2))Stone=*It;
        }
        return Owned==2 && Pet.IsValid() && Farmer.IsValid() && Craft.IsValid() && Farm.IsValid() && Crate.IsValid() && Brush.IsValid() && Stone.IsValid();
    }

    bool HouseMatches(const TArray<FHomeModuleRecord>& Layout,int32 Stored) const
    {
        if(Layout.Num()!=House.Num())return false;
        for(const auto& Original:House)
        {
            const auto* Current=Layout.FindByPredicate([&](const FHomeModuleRecord& R){return R.Id==Original.Id;});
            if(!Current || Current->Definition!=Original.Definition || Current->FloorId!=Original.FloorId ||
                !Current->Transform.Equals(Original.Transform,.01) || Current->PaidMaterials!=Original.PaidMaterials ||
                !Current->PaidExtraItems.OrderIndependentCompareEqual(Original.PaidExtraItems) || Current->DoorState!=Original.DoorState ||
                Current->bUnderConstruction || Current->ConstructionCrateId.IsValid() || Current->ConstructionWork!=0 ||
                !Current->ConstructionOriginalDefinition.IsNull())return false;
            auto Expected=Original.StoredItems;
            if(Original.Id==CrateId && Stored>0)Expected.Add(Material,Stored);
            if(!Expected.OrderIndependentCompareEqual(Current->StoredItems))return false;
        }
        return true;
    }

    bool Start()
    {
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("SeedSupplyInput"),0));
        if(!Source || Source->FormatVersion!=FrontierCurrentSaveVersion || !Hero->LoadProgress(TEXT("SeedSupplyInput")))
            return Finish(false,TEXT("source-load"));
        House=Source->HomeModules;
        for(const auto& R:House)
        {
            if(R.bUnderConstruction || !R.Definition.Get())return Finish(false,TEXT("source-module"));
            if(R.Definition->Kind==EHomeModuleKind::Storage)CrateId=R.Id;
        }
        for(const auto& R:Source->Facilities)
        {
            if(R.Specialty==EWorkSpecialty::Crafting)CraftId=R.Id;
            if(R.Specialty==EWorkSpecialty::Farming)FarmId=R.Id;
        }
        for(const auto& R:Source->Creatures)if(R.bOwned && R.Definition.Get())
        {
            if(R.Definition->Form==ECreatureForm::Ember)PetId=R.Id;
            if(R.Definition->Form==ECreatureForm::Leaf)FarmerId=R.Id;
        }
        if(!Bind())return Finish(false,TEXT("source-identities"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_SOURCE worker=%s farmer=%s brush=%d stone=%d material=%d fiber=%d crate=%d bag=%d house=%d"),
            *PetId.ToString(),*FarmerId.ToString(),Brush->Remaining,Stone->Remaining,Craft->CraftInventory->Count(Material),
            Craft->CraftInventory->Count(EFrontierItem::Fiber),Crate->StorageInventory->Count(Material),Hero->Inventory->Count(Material),House.Num());
        if(House.Num()!=7 || Source->Facilities.Num()!=4 || !HouseMatches(HomeLayout::Collect(World),0))return Finish(false,TEXT("source-house"));
        if(Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest || Pet->bResumeWorkAfterRest || Pet->Experience!=24 ||
           Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Farmer->Experience!=44)return Finish(false,TEXT("source-assignments"));
        if(Craft->CraftInventory->Count(Material)!=4 || Craft->CraftInventory->Count(EFrontierItem::Fiber)!=1 ||
            !Craft->CraftRecipeId.IsNone() || Craft->CraftWork!=0 || Hero->Inventory->Count(Material)!=0 || Crate->StorageInventory->Count(Material)!=0)
            return Finish(false,TEXT("source-inventory"));
        InitialBrush=Brush->Remaining;
        InitialStone=Stone->Remaining;
        if(!Brush->Definition || !Stone->Definition || Brush->Definition->OutputItem!=Material || Stone->Definition->OutputItem!=Material ||
            InitialBrush!=3 || InitialStone!=5)return Finish(false,TEXT("source-material-nodes"));
        for(const auto& R:Source->ResourceNodes)if(R.Id!=Brush->PersistentId && R.Id!=Stone->PersistentId)OtherResources.Add(R.Id,R.Remaining);
        Bag=Hero->Inventory->GetStacks();
        Workshop=Craft->CraftInventory->GetStacks();
        InitialHealth=Hero->Health;
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();LastFarmer=Farmer->GetActorLocation();
        VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();VelocityFarmer=Farmer->GetVelocity();
        At=LastTime=World->GetTimeSeconds();
        Deadline=FPlatformTime::Seconds()+150;
        Input=NewObject<UHomeMovementProbe>(Hero);
        Input->RegisterComponent();
        return true;
    }

    bool SupplyMatches() const
    {
        const int32 Plant=InitialBrush-Brush->Remaining,Rock=InitialStone-Stone->Remaining;
        if(Plant<0 || Plant>3 || Rock<0 || Rock>5 || (Rock>0 && Plant!=3) || (Withdrawn && Plant+Rock!=8) ||
            (Deposited && !Withdrawn) || Pet->Cargo->Count()!=0 || Farmer->Cargo->Count()!=0 ||
            !Craft->CraftRecipeId.IsNone() || Craft->CraftWork!=0)return false;
        auto ExpectedBag=Bag,ExpectedWorkshop=Workshop;
        if(Plant+Rock>0)ExpectedBag.Add(Material,Deposited?0:Plant+Rock+(Withdrawn?4:0));
        if(Withdrawn)ExpectedWorkshop.Add(Material,0);
        if(!Hero->Inventory->GetStacks().OrderIndependentCompareEqual(ExpectedBag) ||
            !Craft->CraftInventory->GetStacks().OrderIndependentCompareEqual(ExpectedWorkshop) ||
            !HouseMatches(HomeLayout::Collect(World),Deposited?12:0))return false;
        int32 Count=0;
        for(TActorIterator<AResourceNode> It(World);It;++It)if(*It!=Brush.Get() && *It!=Stone.Get())
        {
            const auto* Before=OtherResources.Find(It->PersistentId);
            if(!Before || *Before!=It->Remaining)return false;
            ++Count;
        }
        return Count==OtherResources.Num();
    }

    bool CheckMovement()
    {
        const double Now=World->GetTimeSeconds(),Dt=Now-LastTime;
        if(!Pet.IsValid() || !Farmer.IsValid() || !Crate.IsValid() || !Craft.IsValid() || !Farm.IsValid() ||
            !Stone.IsValid() || !Brush.IsValid() || !Input.IsValid() || FPlatformTime::Seconds()>Deadline)return Finish(false,TEXT("lifetime"));
        if(!Motion(Hero,LastH,VelocityH,Dt) || !Motion(Pet.Get(),LastP,VelocityP,Dt) || !Motion(Farmer.Get(),LastFarmer,VelocityFarmer,Dt))
            return Finish(false,TEXT("motion"));
        if(!Pet->IsActorTickEnabled() || !Farmer->IsActorTickEnabled() || Pet->Health<=0 || Farmer->Health<=0 ||
            Hero->Health!=InitialHealth || Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work ||
            Pet->Tamer!=Hero->GetController() || Farmer->Tamer!=Hero->GetController())return Finish(false,TEXT("health-or-farmer"));
        HeroTravel+=FVector::Dist(LastH,Hero->GetActorLocation());
        PetTravel+=FVector::Dist(LastP,Pet->GetActorLocation());
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();LastFarmer=Farmer->GetActorLocation();
        VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();VelocityFarmer=Farmer->GetVelocity();
        LastTime=Now;
        if(Now>=NextDiagnostic)
        {
            NextDiagnostic=Now+4;
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_STATE phase=%d hero=%s pet=%s brush=%d stone=%d bag=%d workshop=%d crate=%d cargo=%d"),
                Phase,*LastH.ToString(),*LastP.ToString(),Brush->Remaining,Stone->Remaining,Hero->Inventory->Count(Material),
                Craft->CraftInventory->Count(Material),Crate->StorageInventory->Count(Material),Pet->Cargo->Count());
        }
        return true;
    }

    bool Gather(AResourceNode* Node,int32 Next,FVector Waypoint)
    {
        if(Phase==1 || Phase==3)
        {
            const int32 Status=Move();
            if(Status<0)return Finish(false,TEXT("resource-walk"));
            if(Status==0)return true;
            Face(Node->GetActorLocation());
            if(Hero->TraceResource()!=Node || !CFInputQA::Press(Hero,EKeys::M) || !Hero->Gathering->IsGathering())
                return Finish(false,TEXT("resource-input"));
            ++Phase;At=LastTime;
            return true;
        }
        Face(Node->GetActorLocation());
        if(Node->Remaining>0)
        {
            if(!Hero->Gathering->IsGathering() || LastTime-At>15)return Finish(false,TEXT("resource-interrupted"));
            return true;
        }
        if(!CFInputQA::Release(Hero,EKeys::M) || !Plan(Waypoint,Next))return Finish(false,TEXT("resource-leave"));
        return true;
    }

    bool Tick()
    {
        if(!CheckMovement())return false;
        if(Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest || Pet->Experience!=24 || Farmer->Experience!=44)
            return Finish(false,TEXT("supply-assignments"));
        if(!SupplyMatches())return Finish(false,TEXT("supply-budget"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(-900,-700,40),0) || Finish(false,TEXT("west-plan"));
        }
        if(Phase==1 || Phase==2)return Gather(Brush.Get(),3,FVector(-850,-60,40));
        if(Phase==3 || Phase==4)return Gather(Stone.Get(),5,FVector(-900,-700,40));
        const int32 Status=Move();
        if(Status<0)return Finish(false,TEXT("walk"));
        if(Status==0)return true;
        switch(Phase)
        {
        case 0:return Plan(FVector(-650,300,40),1) || Finish(false,TEXT("brush-plan"));
        case 5:return Plan(FVector(-700,-700,40),6) || Finish(false,TEXT("workshop-plan"));
        case 6:
            Face(Craft->GetActorLocation()+FVector(0,0,25));
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
                Hero->Storage->GetWorkshop()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::Left))return Finish(false,TEXT("withdraw-crafted"));
            Withdrawn=true;
            if(!SupplyMatches() || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return Finish(false,TEXT("withdraw-check"));
            return Plan(FVector(-850,-400,40),7) || Finish(false,TEXT("door-approach"));
        case 7:return Plan(FVector(-450,-400,40),8) || Finish(false,TEXT("door-plan"));
        case 8:return Plan(FVector(-50,-400,100),9) || Finish(false,TEXT("inside-plan"));
        case 9:
            Face(Crate->GetActorLocation()+FVector(0,0,40));
            if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetCrate()!=Crate.Get() ||
                !CFInputQA::Press(Hero,EKeys::Right))return Finish(false,TEXT("crate-deposit"));
            Deposited=true;
            if(!SupplyMatches() || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return Finish(false,TEXT("deposit-check"));
            return Plan(FVector(-800,-400,40),10) || Finish(false,TEXT("leave-plan"));
        case 10:
            if(!Deposited || HeroTravel<2000 || !Hero->SaveProgress(TEXT("WorkshopExpansionSupplied")) ||
                !Hero->LoadProgress(TEXT("WorkshopExpansionSupplied")) || !Bind())return Finish(false,TEXT("supply-reload"));
            if(!SupplyMatches() || Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest ||
                Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Hero->Health!=InitialHealth ||
                !Hero->GetActorLocation().Equals(LastH,.01) || !Pet->GetActorLocation().Equals(LastP,.01) ||
                !Farmer->GetActorLocation().Equals(LastFarmer,.01))return Finish(false,TEXT("supply-restore"));
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_LEDGER PASS crafted=4 gathered=8 crate=12 houseUntouched=1 brush=3 stone=5 restored=1 travel=%.1f"),HeroTravel);
            return Finish(true,TEXT("supplied-original-crate"));
        default:return Finish(false,TEXT("unexpected-phase"));
        }
    }
};
}

void RunWorkshopExpansionScenario(UWorld* World,ACFPlayerCharacter* Hero)
{
    auto S=MakeShared<FWorkshopExpansion>();
    S->World=World;S->Hero=Hero;
    if(!S->Start())return;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->Tick();}));
}
