#include "ConstructionScenario.h"
#include "JourneyMovementQA.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "FrontierSaveGame.h"
#include "HomeLayout.h"
#include "HomeModule.h"
#include "InventoryComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace
{
// 从真实改建中途档出发；只在隔离槽中额外占用背包容量，不补施工库存或修改工作量。
struct FRenovationFinishQA : FJourneyMovementQA
{
    static constexpr auto Material=EFrontierItem::Material;
    static constexpr int32 FullBag=UInventoryComponent::StackLimit-4;
    TWeakObjectPtr<AHomeModule> Site,Box;
    FGuid SiteId,BoxId;
    TArray<FHomeModuleRecord> Original;
    int32 Devices=0,Leg=0;
    bool LoadedWaiting=false;
    float StartStamina=0,StartNutrition=0;
    bool IdleEveryFrame=true,KeptFeedback=true;
    FString SavedFeedback;
    bool End(bool Pass,const TCHAR* Reason)
    {
        if(Input.IsValid())Input->Direction=FVector::ZeroVector;
        CFInputQA::Release(Hero,EKeys::LeftShift);
        UE_LOG(LogTemp,Display,TEXT("CF_FINISH_WAIT %s reason=%s phase=%d bag=%d hero=%s pet=%s feedback=%s"),Pass?TEXT("PASS"):TEXT("FAIL"),
            Reason,Phase,Hero->Inventory->Count(Material),*Hero->GetActorLocation().ToString(),
            Pet.IsValid()?*Pet->GetActorLocation().ToString():TEXT("无"),*Hero->Feedback);
        FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);return false;
    }
    bool Bind()
    {
        Site.Reset();Box.Reset();Pet.Reset();
        for(TActorIterator<ACreatureCharacter> It(World);It;++It)if(It->PersistentId==PetId && It->Tamer==Hero->GetController())Pet=*It;
        for(TActorIterator<AHomeModule> It(World);It;++It)
        {
            if(It->PersistentId==SiteId)Site=*It;
            if(It->PersistentId==BoxId)Box=*It;
        }
        return Pet.IsValid() && Site.IsValid() && Box.IsValid() && Box->GetKind()==EHomeModuleKind::Storage &&
            Site->GetKind()==EHomeModuleKind::Doorway && Site->Definition->MaterialCost==8;
    }
    bool Initialize(const UFrontierSaveGame* Source)
    {
        if(!Source || Source->FormatVersion<36 || Source->FormatVersion>FrontierCurrentSaveVersion ||
            Source->HomeModules.Num()!=19 || Source->Facilities.Num()!=2 || !Hero->LoadProgress(TEXT("RenovationInput")))return false;
        PetId=FGuid(0x1209AAFE,0x4D5C4544,0x1D65AF94,0x1B0435D1);
        const auto* Worker=Source->Creatures.FindByPredicate([this](const FCreatureSaveRecord& C){return C.Id==PetId;});
        if(!Worker || !Worker->bOwned || !Worker->ConstructionModuleId.IsValid())return false;
        SiteId=Worker->ConstructionModuleId;
        const auto* Building=Source->HomeModules.FindByPredicate([this](const FHomeModuleRecord& M){return M.Id==SiteId;});
        if(!Building || !Building->bUnderConstruction || !Building->ConstructionCrateId.IsValid())return false;
        BoxId=Building->ConstructionCrateId;
        if(!Bind() || !Hero->GetActorLocation().Equals(Source->PlayerTransform.GetLocation(),.01) ||
            !Pet->GetActorLocation().Equals(Worker->Transform.GetLocation(),.01) || Pet->Stamina!=Worker->Stamina ||
            Pet->Construction->GetSite()!=Site.Get() || !Site->ConstructionOriginalDefinition || Site->PaidMaterials!=10 ||
            Site->ConstructionOriginalDefinition->Kind!=EHomeModuleKind::Window || Pet->Activity!=ECreatureActivity::Work)return false;
        Original=HomeLayout::Collect(World);
        Devices=Hero->Inventory->Count(EFrontierItem::CaptureDevice);
        const int32 Stock=Box->StorageInventory->Count(Material),Carried=Pet->Cargo->Count(),Delivered=Site->StorageInventory->Count(Material);
        if(LoadedWaiting)
        {
            if(Source->FormatVersion!=FrontierCurrentSaveVersion || Stock!=0 || Carried!=0 || Delivered!=8 ||
                Site->ConstructionWork!=6 || Hero->Inventory->Count(Material)!=FullBag)return false;
        }
        else if(Stock!=5 || Carried!=3 || Delivered!=0 || Site->ConstructionWork!=0 || Hero->Inventory->Count(Material)!=0)return false;
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();
        LastTime=At=World->GetTimeSeconds();Input=NewObject<UHomeMovementProbe>(Hero);Input->RegisterComponent();
        Phase=LoadedWaiting?1:0;
        UE_LOG(LogTemp,Display,TEXT("CF_FINISH_SOURCE PASS version=%d waiting=%d stock=%d carried=%d supplied=%d oldPaid=10 worker=%s site=%s"),
            Source->FormatVersion,LoadedWaiting,Stock,Carried,Delivered,*PetId.ToString(),*SiteId.ToString());
        return true;
    }
    bool Retained() const
    {
        const auto Modules=HomeLayout::Collect(World);
        FString Why;
        if(Modules.Num()!=19 || !HomeLayout::Validate(Modules,Why))return false;
        for(const auto& Old:Original)
        {
            const auto* Now=Modules.FindByPredicate([&Old](const FHomeModuleRecord& M){return M.Id==Old.Id;});
            if(!Now || Old.FloorId!=Now->FloorId || !Old.Transform.Equals(Now->Transform,.01) ||
                Old.Definition!=Now->Definition || (Old.Id!=SiteId && Old.PaidMaterials!=Now->PaidMaterials))return false;
        }
        return true;
    }
    bool PaidOnce() const
    {
        return !Site->bUnderConstruction && Site->PaidMaterials==8 && !Site->ConstructionOriginalDefinition &&
            Site->ConstructionWork==0 && !Site->ConstructionCrateId.IsValid() && Pet->Activity==ECreatureActivity::Follow &&
            !Pet->Construction->GetSite() && !Pet->Construction->IsWorking() && !Pet->Cargo->Count() &&
            !Box->StorageInventory->Count(Material) && !Site->StorageInventory->Count(Material) &&
            Hero->Inventory->Count(EFrontierItem::CaptureDevice)==Devices+1 && Hero->Inventory->Count(Material)==FullBag-3+5;
    }
    bool Tick()
    {
        const double Now=World->GetTimeSeconds(),Delta=Now-LastTime;
        if(FPlatformTime::Seconds()>Deadline || Now-At>45 || !Pet.IsValid() || !Site.IsValid() || !Box.IsValid())return End(false,TEXT("lifetime"));
        if(!Motion(Hero,LastH,VelocityH,Delta) || !Motion(Pet.Get(),LastP,VelocityP,Delta) ||
            Hero->Health<=0 || Pet->Health<=0 || !Pet->IsActorTickEnabled())return End(false,TEXT("continuity"));
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();LastTime=Now;
        if(Phase<=3)
        {
            if(!Site->bUnderConstruction || Site->ConstructionCrateId!=BoxId || !Site->ConstructionOriginalDefinition ||
                Site->ConstructionOriginalDefinition->Kind!=EHomeModuleKind::Window || Site->PaidMaterials!=10 ||
                Pet->Construction->GetSite()!=Site.Get() || Pet->Activity!=ECreatureActivity::Work ||
                Box->StorageInventory->Count(Material)+Pet->Cargo->Count()+Site->StorageInventory->Count(Material)!=8 ||
                Hero->Inventory->Count(Material)!=(Phase==0?0:FullBag) ||
                Hero->Inventory->Count(EFrontierItem::CaptureDevice)!=Devices)return End(false,TEXT("held-budget"));
        }
        if(Phase==0)
        {
            if(Site->ConstructionWork<.75f)return true;
            if(Site->ConstructionWork>=6 || Site->StorageInventory->Count(Material)!=8 ||
                !Hero->Inventory->AddItem(Material,FullBag))return End(false,TEXT("fixture"));
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_FIXTURE bag=%d supplied=8 work=%.2f"),FullBag,Site->ConstructionWork);
            Phase=1;At=Now;return true;
        }
        if(Phase==1)
        {
            if(Site->ConstructionWork<6 || Now-At<.35)return true;
            if(!Retained() || !Hero->SaveProgress(TEXT("RenovationWaiting")))return End(false,TEXT("wait-save"));
            const auto* Saved=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("RenovationWaiting"),0));
            if(!Saved || Saved->FormatVersion!=FrontierCurrentSaveVersion || Saved->InventoryStacks.FindRef(Material)!=FullBag ||
                !Saved->HomeModules.ContainsByPredicate([this](const FHomeModuleRecord& M){
                    return M.Id==SiteId && M.ConstructionCrateId==BoxId && M.bUnderConstruction && M.ConstructionWork==6 &&
                        M.PaidMaterials==10 && M.StoredItems.FindRef(Material)==8 && !M.ConstructionOriginalDefinition.IsNull();
                }))return End(false,TEXT("wait-snapshot"));
            SavedFeedback=Hero->Feedback;StartStamina=Pet->Stamina;StartNutrition=Pet->Nutrition;
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_HOLD_BEGIN stamina=%.3f nutrition=%.3f working=%d status=%s"),StartStamina,StartNutrition,Pet->Construction->IsWorking(),*Site->ConstructionStatus(Hero));
            At=Now;Phase=2;return true;
        }
        if(Phase==2)
        {
            IdleEveryFrame &= !Pet->Construction->IsWorking() && FMath::IsNearlyEqual(Pet->Stamina,StartStamina,.001f);
            KeptFeedback &= Hero->Feedback==SavedFeedback;
            if(Now-At>1 && Photo(TEXT("Waiting"),Site->GetActorLocation()+FVector(0,-150,150)))return true;
            if(Now-At<4 || FPlatformTime::Seconds()<ShotUntil)return true;
            const auto Status=Site->ConstructionStatus(Hero);
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_OBSERVE seconds=%.2f before=%.3f after=%.3f working=%d messageKept=%d stock=%d oldPaid=%d bag=%d status=%s"),
                Now-At,StartStamina,Pet->Stamina,Pet->Construction->IsWorking(),KeptFeedback,Site->StorageInventory->Count(Material),Site->PaidMaterials,Hero->Inventory->Count(Material),*Status);
            if(!IdleEveryFrame || !KeptFeedback || Pet->Nutrition>=StartNutrition || Site->ConstructionWork!=6 ||
                !Retained() || !Status.Contains(TEXT("等待完工")) || !Status.Contains(TEXT("5份")) ||
                !Status.Contains(TEXT("背包")) || Status.Contains(TEXT("正在施工")))return End(false,TEXT("idle"));
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_IDLE PASS staminaStable=1 nutritionPaid=1 feedbackKept=1 oldPaid=10 supplied=8 bag=995"));
            // 沿原屋西侧向北绕行，避开仍然承重的窗墙，前往无遮挡的固定工作台。
            if(!Plan(FVector(-1250,-270,40),3))return End(false,TEXT("corner-path"));
            At=Now;return true;
        }
        if(Phase==3)
        {
            if(!FMath::IsNearlyEqual(Pet->Stamina,StartStamina,.001f) || Pet->Construction->IsWorking())return End(false,TEXT("walk-wait"));
            const int32 Result=Move();
            if(Result<0)return End(false,TEXT("walk"));
            if(!Result)return true;
            if(!Hero->IsNearWorkStation())
            {
                const FVector Steps[]={FVector(-750,-80,40),FVector(-640,90,40)};
                if(Leg>=2 || !Plan(Steps[Leg++],3))return End(false,TEXT("workstation"));
                return true;
            }
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_REACH PASS stationVisible=1 hero=%s"),*LastH.ToString());
            if(!CFInputQA::Press(Hero,EKeys::One) || Hero->Inventory->Count(Material)!=FullBag-3 ||
               Hero->Inventory->Count(EFrontierItem::CaptureDevice)!=Devices+1)return End(false,TEXT("craft"));
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_SPACE PASS input=1 spent=3 bag=992 deviceAdded=1"));
            Phase=4;At=Now;return true;
        }
        if(Phase==4)
        {
            if(Site->bUnderConstruction)
            {
                if(Now-At>2 || Hero->Inventory->Count(Material)!=FullBag-3)return End(false,TEXT("settle"));
                return true;
            }
            if(!PaidOnce() || !Retained() || !FMath::IsNearlyEqual(StartStamina,Pet->Stamina,.001f))return End(false,TEXT("completion"));
            UE_LOG(LogTemp,Display,TEXT("CF_FINISH_SETTLED PASS cost=8 refund=5 bag=997 oldWall=0 identity=1 seconds=%.3f"),Now-At);
            At=Now;Phase=5;return true;
        }
        if(!PaidOnce())return End(false,TEXT("double-refund"));
        if(Now-At<1.5)return true;
        if(Phase==5)
        {
            if(!Hero->SaveProgress(TEXT("RenovationDone")) || !Hero->LoadProgress(TEXT("RenovationDone")) || !Bind() ||
                !PaidOnce() || !Retained())return End(false,TEXT("save"));
            LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();
            At=Now;Phase=6;return true;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_FINISH_ONCE PASS saved=1 reloaded=1 bag=997 modules=19 retained=18 sameWorker=1"));
        return End(true,TEXT("complete"));
    }
};
}

void RunRenovationFinishScenario(UWorld* World,ACFPlayerCharacter* Hero)
{
    auto State=MakeShared<FRenovationFinishQA>();
    State->World=World;State->Hero=Hero;State->Deadline=FPlatformTime::Seconds()+100;
    State->LoadedWaiting=FParse::Param(FCommandLine::Get(),TEXT("CFFinishResume"));
    State->Preview=FParse::Param(FCommandLine::Get(),TEXT("CFRenovationPreview"));
    if(State->Preview)
    {
        State->Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("RenovationPreview")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        IFileManager::Get().MakeDirectory(*State->Root,true);
        UE_LOG(LogTemp,Display,TEXT("CF_RENOVATION_PREVIEW_ROOT %s"),*State->Root);
    }
    const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("RenovationInput"),0));
    if(!State->Initialize(Source)){State->End(false,TEXT("input"));return;}
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State](float){return State->Tick();}));
}
