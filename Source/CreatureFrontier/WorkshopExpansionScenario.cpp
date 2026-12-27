#include "HomeScenario.h"
#include "JourneyMovementQA.h"
#include "BaseBuildingComponent.h"
#include "HomeBuildingComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "CreatureDefinition.h"
#include "CompanionCargoComponent.h"
#include "CompanionConstructionComponent.h"
#include "ConstructionSupply.h"
#include "FrontierSaveGame.h"
#include "HomeModule.h"
#include "InventoryComponent.h"
#include "PlayerGatheringComponent.h"
#include "ResourceDefinition.h"
#include "ResourceNode.h"
#include "StorageInteractionComponent.h"
#include "WorkStation.h"
#include "WildEncounter.h"
#include "CraftingCatalog.h"
#include "FarmCropComponent.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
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

    bool FromBlocked=false;
    bool SawContact=false;
    FVector BlockedWorker;
    bool EntranceTrace=false;
    double NextCrateTrace=0;
    bool Courtyard=false,PatioLife=false,Production=false;
    bool Restoring=false, BenchSupply=false, OneTrip=false;
    FGuid SupplySiteId;
    // 改建中的北墙单独核对，不能混入只接受已完工模块的九件基线。
    bool NorthPassage=false;
    FHomeModuleRecord NorthRecord;
    bool ShiftHeld=false;
    bool Carried=false;
    TWeakObjectPtr<AHomeModule> Ground,Fence;
    FGuid GroundId,FenceId;
    static FVector GroundPosition(){return FVector(0,0,-40);}
    static FVector FencePosition(){return FVector(0,200,-30);}
    static FVector Observer(){return FVector(420,60,40);}
    static FVector AimPoint(bool IsFence,bool Front)
    {
        if(Front)return FVector(-400,-400,-50);
        return IsFence?FVector(40,150,-30):GroundPosition()-FVector(0,0,10);
    }

    void Shift(bool Hold)
    {
        auto* Controller=CastChecked<APlayerController>(Hero->GetController());
        Controller->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,EKeys::RightShift,Hold?IE_Pressed:IE_Released,Hold?1.f:0.f,false,FPlatformTime::Cycles64()));
        ShiftHeld=Hold;
    }

    bool ChooseWorker()
    {
        Face(Pet->GetActorLocation());
        return Hero->TraceCreature()==Pet.Get() && CFInputQA::Press(Hero,EKeys::L) &&
            Hero->IsCommandTarget(Pet.Get()) && !Hero->IsCommandTarget(Farmer.Get());
    }

    bool BeginSite(bool IsFence,bool Front=false)
    {
        const auto Kind=IsFence?EHomeModuleKind::Fence:EHomeModuleKind::Floor;
        Face(AimPoint(IsFence,Front));
        if(!CFInputQA::Press(Hero,EKeys::B) || !CFInputQA::Press(Hero,EKeys::Eight))return Finish(false,TEXT("building-mode"));
        for(int32 I=0;Hero->HomeBuilding->Selected!=Kind && I<static_cast<int32>(EHomeModuleKind::Count);++I)
            if(!CFInputQA::Press(Hero,EKeys::V))return Finish(false,TEXT("select-module"));
        if(Hero->HomeBuilding->Selected!=Kind)return Finish(false,TEXT("module-kind"));
        const int32 Shortfall=IsFence?4:8;
        if(!Hero->HomeBuilding->GetHint().Contains(FString::Printf(TEXT("背包还差%d份材料"),Shortfall)) ||
            !Hero->HomeBuilding->GetHint().Contains(TEXT("按住右Shift规划工地")) ||
            !Hero->GetDeliverySelectionStatus().Contains(TEXT("B退出建造后")))
            return Finish(false,TEXT("direct-vs-planned"));
        Shift(true);
        Phase=Front?36:IsFence?26:24;
        At=LastTime;
        return true;
    }

    bool WalkToObserver()
    {
        const FVector Goal=Observer();
        if(Plan(Goal,37))return true;
        auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        FNavLocation From,To;
        const bool HasStart=Nav && Nav->ProjectPointToNavigation(LastH,From,FVector(60,60,160));
        const bool HasGoal=Nav && Nav->ProjectPointToNavigation(Goal,To,FVector(60,60,160));
        const auto* Path=HasGoal?UNavigationSystemV1::FindPathToLocationSynchronously(World,LastH,To.Location,Hero):nullptr;
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_PATH from=%s projected=%s to=%s projected=%s locked=%d points=%d partial=%d"),
            *LastH.ToString(),HasStart?*From.Location.ToString():TEXT("none"),*Goal.ToString(),HasGoal?*To.Location.ToString():TEXT("none"),
            UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World),Path?Path->PathPoints.Num():0,Path?Path->IsPartial():0);
        return Finish(false,TEXT("side-path"));
    }

    bool CheckObstructedSite()
    {
        const auto Aim=AimPoint(false,true);
        Face(Aim);
        Hero->HomeBuilding->UpdatePreview();
        const auto* PreviewActor=Hero->HomeBuilding->GetPreview();
        if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift) ||
            !PreviewActor || PreviewActor->IsHidden() || !PreviewActor->GetActorLocation().Equals(FVector(-400,-400,-40),.01) ||
            !Hero->HomeBuilding->GetHint().Contains(TEXT("与固定工作台重叠")))
        {
            if(LastTime-At<2)return true;
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_OBSTACLE hint=%s"),*Hero->HomeBuilding->GetHint());
            return Finish(false,TEXT("front-obstacle"));
        }
        if(Photo(TEXT("Occupied"),Aim))return true;
        if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton))return Finish(false,TEXT("negative-click"));
        Shift(false);
        if(!CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive() ||
            !HouseMatches(HomeLayout::Collect(World),12) || !ConstructionMatches())return Finish(false,TEXT("illegal-front-site"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_OCCUPIED PASS station=1 blocked=1 stock=12 modules=7"));
        return WalkToObserver();
    }

    bool ConfirmSite(bool IsFence)
    {
        const auto Position=IsFence?FencePosition():GroundPosition();
        const auto Aim=AimPoint(IsFence,false);
        Face(Aim);
        Hero->HomeBuilding->UpdatePreview();
        const auto* PreviewActor=Hero->HomeBuilding->GetPreview();
        if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift) ||
            !PreviewActor || PreviewActor->IsHidden() || !PreviewActor->GetActorLocation().Equals(Position,.01) ||
            !Hero->HomeBuilding->GetHint().Contains(TEXT("可以建造：左键放施工架，暂不扣料")))
        {
            if(LastTime-At<3)return true;
            FString Reason;
            const bool Allowed=Hero->HomeBuilding->ValidatePlacement(FTransform(Position),IsFence?Ground->PersistentId:FGuid(),Reason,true);
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_PREVIEW allowed=%d expected=%s actual=%s reason=%s hint=%s"),
                Allowed,*Position.ToString(),PreviewActor?*PreviewActor->GetActorLocation().ToString():TEXT("none"),*Reason,*Hero->HomeBuilding->GetHint());
            return Finish(false,TEXT("site-preview"));
        }
        if(Photo(IsFence?TEXT("FencePlan"):TEXT("FloorPlan"),Aim))return true;
        if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton))return Finish(false,TEXT("site-confirm"));
        Shift(false);
        if(!CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive())return Finish(false,TEXT("site-close"));
        auto& Target=IsFence?Fence:Ground;
        for(TActorIterator<AHomeModule> It(World);It;++It)
            if(!It->bPreview && !It->bStaged && It->bUnderConstruction && It->GetActorLocation().Equals(Position,.01))Target=*It;
        if(!Target.IsValid() || Target->GetKind()!=(IsFence?EHomeModuleKind::Fence:EHomeModuleKind::Floor) ||
            Target->FloorId!=(IsFence?Ground->PersistentId:FGuid()) || Target->PaidMaterials!=0 ||
            Target->Definition->MaterialCost!=(IsFence?4:8) || Target->StorageInventory->Count(Material)!=0 ||
            Crate->StorageInventory->Count(Material)!=(IsFence?4:12))return Finish(false,TEXT("site-cost"));
        if(IsFence)FenceId=Target->PersistentId;
        else GroundId=Target->PersistentId;
        if(!IsFence)
        {
            Phase=38;At=LastTime;
            return true;
        }
        Phase=28;At=LastTime;
        return true;
    }

    bool AssignSite(bool IsFence)
    {
        auto* Site=IsFence?Fence.Get():Ground.Get();
        const FVector Target=IsFence?Site->ConstructionAnchor()+FVector(160,0,70):Site->ConstructionAnchor()+FVector(0,0,5);
        Face(Target);
        if(AHomeModule::TraceConstruction(Hero)!=Site)
        {
            if(LastTime-At<4)return true;
            return Finish(false,TEXT("aim-site"));
        }
        if(!Site->ConstructionStatus(Hero).Contains(TEXT("所选箱备料充足")) ||
            !Site->ConstructionStatus(Hero).Contains(TEXT("瞄准此处按E派工")))return Finish(false,TEXT("stock-hint"));
        if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) || Hero->GetDeliveryCrate()!=Crate.Get() ||
            !CFInputQA::Press(Hero,EKeys::E) || Pet->Construction->GetSite()!=Site || Site->ConstructionCrateId!=CrateId)
            return Finish(false,TEXT("assign-site"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_ASSIGN part=%d worker=%s crate=%s site=%s"),IsFence,*PetId.ToString(),*CrateId.ToString(),*Site->PersistentId.ToString());
        At=LastTime;Phase=IsFence?30:25;
        return true;
    }

    bool ConstructionMatches() const
    {
        if(!Hero->Inventory->GetStacks().OrderIndependentCompareEqual(Bag) || !Workshop.OrderIndependentCompareEqual(Craft->CraftInventory->GetStacks()) ||
            (GroundId.IsValid() && !Ground.IsValid()) || (FenceId.IsValid() && !Fence.IsValid()) ||
            !Craft->CraftRecipeId.IsNone() || Farmer->Cargo->Count()!=0 || Farmer->Experience!=44 || Pet->Experience!=24 ||
            Pet->CarriedFood!=0 || Pet->CarriedSeeds!=0 || Pet->Cargo->Count()!=Pet->CargoInventory->Count(Material) ||
            Pet->Cargo->Count()>UCompanionCargoComponent::Capacity || Stone->Remaining!=0 || Brush->Remaining!=0)return false;
        auto Layout=HomeLayout::Collect(World);
        FString Why;
        if(!HomeLayout::Validate(Layout,Why))return false;
        const int32 Stored=Crate->StorageInventory->Count(Material);
        int32 Total=Stored+Pet->Cargo->Count();
        for(auto* Module:{Ground.Get(),Fence.Get()})if(Module)
        {
            const bool IsFence=Module==Fence.Get();
            if((IsFence && (!Ground.IsValid() || Ground->bUnderConstruction)) ||
                Module->GetKind()!=(IsFence?EHomeModuleKind::Fence:EHomeModuleKind::Floor) ||
                !Module->GetActorTransform().Equals(FTransform(IsFence?FencePosition():GroundPosition()),.01) ||
                Module->PersistentId!=(IsFence?FenceId:GroundId) || !Module->PaidExtraItems.IsEmpty() ||
                (!Module->bUnderConstruction && Module->StorageInventory->Count(Material)!=0) ||
                Module->FloorId!=(IsFence?Ground->PersistentId:FGuid()) || !Module->GetActorEnableCollision() ||
                Module->PaidMaterials!=(Module->bUnderConstruction?0:IsFence?4:8))return false;
            Total+=Module->PaidMaterials+Module->StorageInventory->Count(Material);
            if(Layout.RemoveAll([Module](const FHomeModuleRecord& R){return R.Id==Module->PersistentId;})!=1)return false;
        }
        return Total==12 && HouseMatches(Layout,Stored);
    }

    bool WaitForConstruction(bool IsFence)
    {
        auto* Site=IsFence?Fence.Get():Ground.Get();
        if(!Site || LastTime-At>68)return Finish(false,TEXT("construction-time"));
        if(Site->bUnderConstruction)
        {
            if(Pet->Construction->GetSite()!=Site || Site->ConstructionCrateId!=CrateId || Pet->WorkSite)
                return Finish(false,TEXT("construction-target"));
            if(Site->ConstructionWork>=1 && Site->ConstructionWork<=5 && Preview)
            {
                const FVector Aim=Site->ConstructionAnchor()+(IsFence?FVector(160,0,70):FVector(0,0,5));
                Face(Aim);
                if(AHomeModule::TraceConstruction(Hero)==Site && Pet->Construction->IsWorking())
                    Photo(IsFence?TEXT("FenceWork"):TEXT("FloorWork"),Aim);
            }
            if(!IsFence && !Carried && Pet->Cargo->Count()==3)
            {
                if(Crate->StorageInventory->Count(Material)!=9 || Site->StorageInventory->Count(Material)!=0 ||
                    !Hero->SaveProgress(TEXT("WorkshopExpansionCarry")))return Finish(false,TEXT("save-cargo"));
                Carried=true;
                UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_CARRY PASS carried=3 crate=9 worker=%s"),*PetId.ToString());
            }
            return true;
        }
        if(!Carried || Pet->Construction->GetSite() || Pet->Cargo->Count()!=0 || Pet->Activity!=ECreatureActivity::Follow ||
            Crate->StorageInventory->Count(Material)!=(IsFence?0:4) || Site->PaidMaterials!=(IsFence?4:8))
            return Finish(false,TEXT("construction-paid"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_BUILT PASS part=%d paid=%d stock=%d travel=%.1f"),
            IsFence,Site->PaidMaterials,Crate->StorageInventory->Count(Material),PetTravel);
        Phase=IsFence?31:29;At=LastTime;
        return true;
    }

    bool VerifyFrame()
    {
        const auto Layout=HomeLayout::Collect(World);
        if(!Ground.IsValid() || !Ground->bUnderConstruction || Ground->PaidMaterials!=0 ||
            HomeLayout::FindFloor(GroundPosition(),Layout).IsValid())return Finish(false,TEXT("unfinished-support"));
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(CourtyardFrame),false,Hero);
        for(const double X:{0.,-195.})
        {
            if(!World->LineTraceSingleByChannel(Hit,FVector(X,0,60),FVector(X,0,-60),ECC_Visibility,Q) ||
                Hit.GetActor()!=Ground.Get() || !FMath::IsNearlyEqual(Hit.ImpactPoint.Z,X==0?-30.:-32.,.5))
                return Finish(false,TEXT("frame-collision"));
        }
        if(Photo(TEXT("Frame"),GroundPosition()))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_FRAME PASS noSupport=1 solids=2"));
        Phase=27;At=LastTime;
        return true;
    }

    bool VerifyEntrance()
    {
        AHomeModule* Door=nullptr;
        for(TActorIterator<AHomeModule> It(World);It;++It)
            if(!It->bPreview && !It->bStaged && It->GetKind()==EHomeModuleKind::Door)Door=*It;
        if(!Door || Door->DoorState!=2)return Finish(false,TEXT("original-door"));
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(CourtyardDoor),false,Hero);
        const auto Blocks=[&](FVector Start,FVector End,AHomeModule* Target)
        {
            return World->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Q) && Hit.GetActor()==Target;
        };
        Face(FVector(-200,-245,95));
        if(AHomeModule::TraceDoor(Hero)!=Door || !CFInputQA::Press(Hero,EKeys::E) || Door->DoorState!=1 ||
           !Blocks(FVector(-470,-400,120),FVector(-50,-400,120),Door))return Finish(false,TEXT("close-original-door"));
        Face(FVector(-200,-400,120));
        if(AHomeModule::TraceDoor(Hero)!=Door || !CFInputQA::Press(Hero,EKeys::E) || Door->DoorState!=2 ||
           Blocks(FVector(-470,-400,120),FVector(-50,-400,120),Door))return Finish(false,TEXT("reopen-original-door"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_DOOR PASS close=1 reopen=1"));
        At=LastTime;Phase=39;
        return true;
    }

    bool CompleteYard()
    {
        if(!Ground.IsValid() || !Fence.IsValid() || Ground->bUnderConstruction || Fence->bUnderConstruction ||
            Ground->PaidMaterials!=8 || Fence->PaidMaterials!=4 || Crate->StorageInventory->Count(Material)!=0 ||
            Pet->Activity!=ECreatureActivity::Follow || Pet->Construction->GetSite() || Pet->Cargo->Count()!=0 ||
            Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Hero->Health!=InitialHealth)return false;
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(CourtyardBuilt),false,Hero);
        Q.AddIgnoredActor(Pet.Get());
        return World->LineTraceSingleByChannel(Hit,FVector(0,0,80),FVector(0,0,-60),ECC_Visibility,Q) &&
            Hit.GetActor()==Ground.Get() && FMath::IsNearlyEqual(Hit.ImpactPoint.Z,-30.,1.) &&
            World->LineTraceSingleByChannel(Hit,FVector(0,50,70),FVector(0,300,70),ECC_Visibility,Q) &&
            Hit.GetActor()==Fence.Get();
    }

    bool WalkYard()
    {
        if(Phase==31)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CompleteYard())return Finish(false,TEXT("courtyard-geometry"));
            if(Photo(TEXT("Courtyard"),FVector(0,65,25)))return true;
            return Plan(FVector(0,0,60),32) || Finish(false,TEXT("courtyard-path"));
        }
        if(Phase==32 || Phase==33 || Phase==34)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("courtyard-walk"));
            if(!R)return true;
            if(Phase==32)
            {
                if(LastH.Z<50 || FVector::Dist2D(LastH,GroundPosition())>55)return Finish(false,TEXT("courtyard-floor"));
                return Plan(FVector(-40,-435,60),33) || Finish(false,TEXT("room-path"));
            }
            if(Phase==33)
            {
                if(LastH.X<=-140 || LastH.Z<50 || FMath::Abs(LastH.Y+400)>140)return Finish(false,TEXT("room-interior"));
                Face(Crate->GetActorLocation()+FVector(0,0,40));
                if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetCrate()!=Crate.Get() ||
                    Crate->StorageInventory->Count(Material)!=0 || !CFInputQA::Press(Hero,EKeys::E))return Finish(false,TEXT("room-crate"));
                return Plan(FVector(-850,-400,40),34) || Finish(false,TEXT("back-outside"));
            }
            At=LastTime;Phase=35;
            return true;
        }
        if(Pet->GetDistanceTo(Hero)>300 || Pet->Activity!=ECreatureActivity::Follow || LastP.X>=-600)
        {
            if(LastTime-At>20)return Finish(false,TEXT("regroup"));
            return true;
        }
        if(PetTravel<300 || LastH.X>=-650 || !CompleteYard() || !Hero->SaveProgress(TEXT("WorkshopExpansionDone")) ||
            !Hero->LoadProgress(TEXT("WorkshopExpansionDone")) || !Bind() || !ConstructionMatches() || !CompleteYard() ||
            !Hero->GetActorLocation().Equals(LastH,.01) || !Pet->GetActorLocation().Equals(LastP,.01) ||
            !Farmer->GetActorLocation().Equals(LastFarmer,.01))return Finish(false,TEXT("yard-restore"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_ROUTE PASS modules=9 original=7 floor=8 fence=4 stock=0 entered=1 exited=1 farmer=1 restored=1 travel=%.1f/%.1f"),HeroTravel,PetTravel);
        return Finish(true,TEXT("courtyard-restored"));
    }

    bool YardTick()
    {
        if(!CheckMovement())return false;
        if(!ConstructionMatches())return Finish(false,TEXT("construction-ledger"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        switch(Phase)
        {
        case -1:
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!ChooseWorker())return Finish(false,TEXT("choose-worker"));
            return Plan(FVector(-450,-400,40),20) || Finish(false,TEXT("front-path"));
        case 20:case 21:case 22:case 23:
        {
            const int32 Status=Move();
            if(Phase==21 && (Status<0 || (LastTime-ProgressAt>1 && LastTime>=NextCrateTrace)))
            {
                TraceEntrance();
                NextCrateTrace=LastTime+1;
            }
            if(Status<0)return Finish(false,TEXT("crate-walk"));
            if(!Status)return true;
            if(Phase==20)return Plan(FVector(-50,-400,100),21) || Finish(false,TEXT("crate-path"));
            if(Phase==21)
            {
                Face(Crate->GetActorLocation()+FVector(0,0,40));
                if(!CFInputQA::Press(Hero,EKeys::V) || Hero->GetDeliveryCrate()!=Crate.Get())return Finish(false,TEXT("select-crate"));
                if(Pet->Activity!=ECreatureActivity::Rest || Pet->WorkSite!=Craft.Get() || Pet->bResumeWorkAfterRest ||
                    Pet->Cargo->Count() || Pet->CarriedFood || Pet->CarriedSeeds)return Finish(false,TEXT("crate-worker-task"));
                UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_CRATE PASS retained=1 stock=12 worker=%s pos=%s nutrition=%.2f"),
                    *PetId.ToString(),*LastP.ToString(),Pet->Nutrition);
                return VerifyEntrance();
            }
            if(Phase==22)return Plan(FVector(-900,-400,40),23) || Finish(false,TEXT("observer-plan"));
            return BeginSite(false,true);
        }
        case 36:return CheckObstructedSite();
        case 37:
        {
            const int32 Status=Move();
            if(Status<0)return Finish(false,TEXT("side-walk"));
            return !Status || BeginSite(false);
        }
        case 38:return VerifyFrame();
        case 39:
            if(LastTime-At<.6 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(-450,-400,40),22) || Finish(false,TEXT("leave-room"));
        case 24:case 26:return ConfirmSite(Phase==26);
        case 27:case 28:return AssignSite(Phase==28);
        case 25:case 30:return WaitForConstruction(Phase==30);
        case 29:
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!Restoring)return BeginSite(true);
            // 重启后施工任务延续，指挥与选箱不延续。玩家重新走到打开的原门口按 V 选箱。
            if(!ChooseWorker())
            {
                if(LastTime-At<8)return true;
                return Finish(false,TEXT("resume-choose-worker"));
            }
            return Plan(FVector(-420,-400,40),40) || Finish(false,TEXT("resume-crate-path"));
        case 40:case 41:
        {
            const int32 Status=Move();
            if(Status<0)return Finish(false,TEXT("resume-walk"));
            if(!Status)return true;
            if(Phase==41)return BeginSite(true);
            Face(Crate->GetActorLocation()+FVector(0,0,40));
            if(!CFInputQA::Press(Hero,EKeys::V) || Hero->GetDeliveryCrate()!=Crate.Get() ||
                !Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) || Crate->StorageInventory->Count(Material)!=4)
                return Finish(false,TEXT("resume-reselect-crate"));
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_RESELECT PASS worker=1 crate=1 stock=4"));
            return Plan(Observer(),41) || Finish(false,TEXT("resume-fence-path"));
        }
        case 31:case 32:case 33:case 34:case 35:return WalkYard();
        default:return Finish(false,TEXT("yard-phase"));
        }
    }

    bool Finish(bool Pass,const TCHAR* Reason)
    {
        if(Input.IsValid())Input->Direction=FVector::ZeroVector;
        CFInputQA::Release(Hero,EKeys::M);
        CFInputQA::Release(Hero,EKeys::LeftShift);
        if(ShiftHeld)Shift(false);
        const FString Feedback=Hero->Feedback;
        if(!Pass)Hero->SaveProgress(TEXT("WorkshopExpansionBlocked"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_%s %s reason=%s phase=%d hero=%s worker=%s feedback=%s"),
            Courtyard?TEXT("YARD"):TEXT("SUPPLY"),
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
        Ground.Reset();Fence.Reset();
        for(TActorIterator<AHomeModule> It(World);It;++It)if(!It->bPreview && !It->bStaged)
        {
            if(It->GetKind()==EHomeModuleKind::Storage && It->PersistentId==CrateId)Crate=*It;
            if(GroundId.IsValid() && It->PersistentId==GroundId)Ground=*It;
            if(FenceId.IsValid() && It->PersistentId==FenceId)Fence=*It;
        }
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
            if(Original.Id==CrateId && (Stored>0 || Courtyard))Expected.Add(Material,Stored);
            if(!Expected.OrderIndependentCompareEqual(Current->StoredItems))return false;
        }
        return true;
    }

    // 单独目录中的正式快捷槽只能读取。核对暂停、确认和继续，不能直接调用读档来代替玩家操作。
    bool LoadQuickSlot()
    {
        auto* InputComponent=Hero->FindComponentByClass<UInputComponent>();
        if(!InputComponent || !CFInputQA::UniqueBindings(Hero) || Hero->IsPauseMenuOpen())return false;
        for(const auto& Binding:InputComponent->KeyBindings)
            if((Binding.Chord.Key==EKeys::Enter || Binding.Chord.Key==EKeys::Escape) && Binding.KeyEvent==IE_Pressed &&
                !Binding.Chord.bShift && !Binding.Chord.bCtrl && !Binding.Chord.bAlt && !Binding.Chord.bCmd &&
                !Binding.bExecuteWhenPaused)return false;
        if(!CFInputQA::Press(Hero,EKeys::F9) || !UGameplayStatics::IsGamePaused(World) || !Hero->IsPauseMenuOpen() ||
            !Hero->IsPauseConfirmationPending() || Hero->GetPauseSelection()!=2)return false;
        if(!CFInputQA::Press(Hero,EKeys::Enter) || Hero->IsPauseConfirmationPending() || !Hero->IsPauseMenuOpen() ||
            !UGameplayStatics::IsGamePaused(World) || !Hero->Feedback.StartsWith(TEXT("读档成功")))return false;
        if(!CFInputQA::Press(Hero,EKeys::Escape) || Hero->IsPauseMenuOpen() || UGameplayStatics::IsGamePaused(World))return false;
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_QUICK PASS F9=1 confirm=1 continued=1 saved=%s"),*FPaths::ProjectSavedDir());
        return true;
    }

    static FTransform Patio(){return FTransform(FRotator::ZeroRotator,FVector(0,100,5),FVector(2,1,.7));}
    FTransform OldBench;
    int32 InitialFood=0;
    bool Confirmed=false;

    bool StartPatio(const UFrontierSaveGame* Source)
    {
        for(const auto& R:House)
        {
            if(R.Definition.Get()->Kind==EHomeModuleKind::Floor && R.Transform.GetLocation().Equals(GroundPosition(),.1))GroundId=R.Id;
            if(R.Definition.Get()->Kind==EHomeModuleKind::Fence && R.Transform.GetLocation().Equals(FencePosition(),.1))FenceId=R.Id;
        }
        auto InitialLayout=HomeLayout::Collect(World);
        if(SupplySiteId.IsValid() && InitialLayout.RemoveAll([this](const auto& R){return R.Id==SupplySiteId;})!=1)
            return Finish(false,TEXT("supply-initial-layout"));
        if(NorthPassage && InitialLayout.RemoveAll([this](const auto& R){return R.Id==NorthRecord.Id;})!=1)
            return Finish(false,TEXT("north-initial"));
        if(House.Num()!=(OneTrip?10:9) || Source->Facilities.Num()!=4 || !Bind() || !Ground.IsValid() || !Fence.IsValid() ||
            Fence->FloorId!=GroundId || !HouseMatches(InitialLayout,0))return Finish(false,TEXT("patio-house"));
        OldBench=Craft->GetActorTransform();Bag=Hero->Inventory->GetStacks();Workshop=Craft->CraftInventory->GetStacks();
        InitialFood=Hero->Inventory->Count(EFrontierItem::Food);
        if (FParse::Param(FCommandLine::Get(),TEXT("CFRenovationTrace")))
            for (TActorIterator<AResourceNode> It(World);It;++It)
                if (It->Definition && It->Definition->OutputItem==EFrontierItem::Fiber)
                    UE_LOG(LogTemp,Display,TEXT("CF_PATIO_FIBER id=%s at=%s remaining=%d regrow=%.2f"),
                        *It->PersistentId.ToString(),*It->GetActorLocation().ToString(),It->Remaining,It->RegrowRemaining);
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_SOURCE bench=%s id=%s pose=%s yaw=%.1f bag=%s stock=%s farm=%s brush=%d/%.1f stone=%d/%.1f xp=%d/%d"),
            *GetNameSafe(Craft.Get()),*CraftId.ToString(),*OldBench.GetLocation().ToString(),OldBench.Rotator().Yaw,*UCraftingCatalog::FormatItems(Bag),
            *UCraftingCatalog::FormatItems(Workshop),*Farm->GetActorLocation().ToString(),Brush->Remaining,Brush->RegrowRemaining,Stone->Remaining,Stone->RegrowRemaining,Pet->Experience,Farmer->Experience);
        if(!Production && (Pet->Experience!=24 || Farmer->Experience!=44 || Pet->Cargo->Count()!=0 ||
           Hero->Inventory->Count(Material)!=0 || Crate->StorageInventory->Count(Material)!=0 ||
           Craft->CraftInventory->Count(EFrontierItem::Fiber)!=1 || Craft->CraftInventory->Count(EFrontierItem::Food)!=0 ||
           Craft->CraftInventory->Count(EFrontierItem::Seeds)!=0 || Farm->Crop->IsOccupied() || Farm->StoredFood!=0 ||
           Pet->Activity!=ECreatureActivity::Follow || Pet->WorkSite || !Craft->CraftRecipeId.IsNone()))return Finish(false,TEXT("patio-source"));
        InitialHealth=Hero->Health;
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();LastFarmer=Farmer->GetActorLocation();
        VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();VelocityFarmer=Farmer->GetVelocity();
        At=LastTime=World->GetTimeSeconds();Deadline=FPlatformTime::Seconds()+180;
        Input=NewObject<UHomeMovementProbe>(Hero);Input->RegisterComponent();
        return true;
    }
    bool LiftBench()
    {
        Face(Craft->GetActorLocation()+FVector(0,-35,25));
        if(Hero->TraceFacility()!=Craft.Get())
        {
            FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(PatioAim),false,Hero);
            const auto Eye=Hero->FirstPersonCamera->GetComponentLocation();
            World->LineTraceSingleByChannel(Hit,Eye,Eye+Hero->FirstPersonCamera->GetForwardVector()*600,ECC_Visibility,Q);
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_SIGHT blocked=%s pet=%d impact=%s"),*GetNameSafe(Hit.GetActor()),Hit.GetActor()==Pet.Get(),*Hit.ImpactPoint.ToString());
            return false;
        }
        return CFInputQA::Press(Hero,EKeys::B) &&
            CFInputQA::Press(Hero,EKeys::Insert) && Hero->Building->IsRelocating();
    }
    bool CheckPatio()
    {
        for(TActorIterator<ACreatureCharacter> It(World);It;++It)
            if(It->Health>0 && (!It->IsActorTickEnabled() || !It->GetActorEnableCollision() || It->GetCharacterMovement()->MovementMode==MOVE_None))return false;
        int32 Regions=0;
        for(TActorIterator<AWildEncounter> It(World);It;++It){++Regions;if(!It->IsActorTickEnabled())return false;}
        return Regions==3 && Craft->PersistentId==CraftId && Ground.IsValid() && Fence.IsValid();
    }

    bool QueueSeeds(){return QueueTableOrder(TEXT("PlantingSeeds"));}
    bool QueueTableOrder(FName Id)
    {
        const auto* Catalog=UCraftingCatalog::Load();
        const int32 Index=Catalog?Catalog->Recipes.IndexOfByPredicate([Id](const FFrontierRecipe& Recipe){return Recipe.Id==Id;}):INDEX_NONE;
        Face(Craft->GetActorLocation()+FVector(0,-35,25));
        if(Index<0 || Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::C) || !Hero->IsBackpackOpen())return false;
        for(int32 I=0;I<Index;++I)if(!CFInputQA::Press(Hero,EKeys::Down))return false;
        return CFInputQA::ShiftPress(Hero,EKeys::Enter) && Craft->bCraftUsesLocalStock && Craft->CraftRecipeId==Id &&
            CFInputQA::Press(Hero,EKeys::C) && !Hero->IsBackpackOpen();
    }

    bool TestPatioRange()
    {
        const FVector Outer(-1000,-900,-50);
        const FTransform Destination(OldBench.GetRotation(),Outer+FVector(0,0,35),OldBench.GetScale3D());
        if(Phase==10)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("range-walk"));
            if(!R)return true;
            if(!LiftBench())return Finish(false,TEXT("range-lift"));
            Phase=11;
        }
        if(Phase==11)
        {
            Face(Outer);Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
            FString Why;
            const bool Valid=Hero->Building->ValidatePlacement(Destination,Why);
            if(!Valid || !Hero->Building->GetPlacementTransform().Equals(Destination,.1))
            {
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_RANGE_PREVIEW pose=%s valid=%d reason=%s"),*Hero->Building->GetPlacementTransform().ToString(),Valid,*Why);
                return Finish(false,TEXT("outer-not-clear"));
            }
            if(!CFInputQA::Press(Hero,EKeys::B) || !QueueSeeds() || !Hero->SaveProgress(TEXT("PatioValid")) ||
                !LiftBench())return Finish(false,TEXT("range-order"));
            Phase=12;
        }
        Face(Outer);Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
        FString Reason;
        const bool Accepted=Hero->Building->ValidatePlacement(Destination,Reason);
        if(!Hero->Building->GetPlacementTransform().Equals(Destination,.1))return Finish(false,TEXT("range-aim"));
        if(Photo(TEXT("Range"),Outer))return true;
        if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton))return Finish(false,TEXT("range-confirm"));
        if(Accepted || !Hero->Building->IsRelocating() || !Craft->GetActorTransform().Equals(OldBench,.1))
        {
            const bool Moved=Craft->GetActorTransform().Equals(Destination,.1);
            const bool Written=Hero->SaveProgress(TEXT("PatioInvalid"));
            const bool Loaded=Written && Hero->LoadProgress(TEXT("PatioInvalid"));
            const auto Feedback=Hero->Feedback;
            const bool Good=Hero->LoadProgress(TEXT("PatioValid"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_BAD_SAVE accepted=%d moved=%d written=%d loaded=%d control=%d feedback=%s"),Accepted,Moved,Written,Loaded,Good,*Feedback);
            return Finish(false,TEXT("range-accepted"));
        }
        if(!Reason.Contains(TEXT("8米")) || !CFInputQA::Press(Hero,EKeys::B) || Craft->CraftRecipeId!=TEXT("PlantingSeeds") ||
            Craft->CraftWork!=0 || !Hero->SaveProgress(TEXT("PatioRangeSafe")))return Finish(false,TEXT("range-state"));
        TArray<uint8> Before,After;
        if(!UGameplayStatics::LoadDataFromSlot(Before,TEXT("PatioRangeSafe"),0))return Finish(false,TEXT("range-read-safe"));
        {
            // 单独的写保护故障注入，不搬动设施，也不变更任何库存、工序或角色。
            TGuardValue<FName> BadRecipe(Craft->CraftRecipeId,FName(TEXT("QA_MissingPatioRecipe")));
            if(Hero->SaveProgress(TEXT("PatioRangeSafe")) || !Hero->Feedback.Contains(TEXT("原存档未覆盖")))
                return Finish(false,TEXT("overwrote-good"));
        }
        if(!UGameplayStatics::LoadDataFromSlot(After,TEXT("PatioRangeSafe"),0) || Before!=After ||
           !Hero->LoadProgress(TEXT("PatioRangeSafe")) || !Bind() || Craft->CraftRecipeId!=TEXT("PlantingSeeds") ||
           !Craft->GetActorTransform().Equals(OldBench,.1) || !Craft->CraftInventory->GetStacks().OrderIndependentCompareEqual(Workshop) ||
           !Hero->Inventory->GetStacks().OrderIndependentCompareEqual(Bag) || !HouseMatches(HomeLayout::Collect(World),0))
            return Finish(false,TEXT("range-control-read"));
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_WRITE_GUARD PASS rejected=1 bytesSame=1 reloaded=1"));
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_RANGE PASS free=1 protected=1 sameActor=1 order=1"));
        return Finish(true,TEXT("patio-range"));
    }

    bool PatioTick()
    {
        if(!CheckMovement())return false;
        if(!CheckPatio())return Finish(false,TEXT("patio-living-world"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(!Hero->Inventory->GetStacks().OrderIndependentCompareEqual(Bag) ||
            !Craft->CraftInventory->GetStacks().OrderIndependentCompareEqual(Workshop) ||
            !HouseMatches(HomeLayout::Collect(World),0) || !Craft->GetActorTransform().Equals(Confirmed?Patio():OldBench,.1))
            return Finish(false,TEXT("patio-integrity"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            // 搬迁和委托本身不依赖伙伴选择，真正派工时再靠近并按 L。
            if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioRange")))
                return Plan(FVector(-700,-700,40),10) || Finish(false,TEXT("range-plan"));
            return Plan(FVector(-700,-700,40),4) || Finish(false,TEXT("bench-approach"));
        }
        if(Phase==4)
        {
            const int32 Status=Move();
            if(Status<0)return Finish(false,TEXT("bench-walk"));
            if(Status==0)return true;
            if(!QueueSeeds() || !LiftBench())return Finish(false,TEXT("patio-lift"));
            Phase=0;
            return true;
        }
        if(Phase>=10 && Phase<=12)return TestPatioRange();
        if(Phase==0)
        {
            const FVector Invalid=Farm->GetActorLocation()+FVector(0,0,25);
            Face(Invalid);
            Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
            if(Photo(TEXT("Rejected"),Invalid))return true;
            if(!Hero->Building->GetHint().Contains(TEXT("设施不能叠放")))return Finish(false,TEXT("stacking-hint"));
            if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton) || !Hero->Building->IsRelocating() ||
                !Craft->GetActorTransform().Equals(OldBench,.1) || !CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive())
                return Finish(false,TEXT("patio-reject-cancel"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_REJECT PASS original=1 cancelled=1 reason=%s"),*Hero->Feedback);
            if(!LiftBench())return Finish(false,TEXT("patio-again"));
            return Plan(FVector(420,60,40),1) || Finish(false,TEXT("patio-plan"));
        }
        if(Phase==1)
        {
            const int32 Result=Move();
            if(Result<0){TraceEntrance();return Finish(false,TEXT("patio-walk"));}
            if(!Result)return true;
            Phase=2;At=LastTime;
        }
        if(Phase==2)
        {
            const FVector Aim=Patio().GetLocation()-FVector(0,0,35);
            Face(Aim);
            Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
            for(int32 I=0;I<4 && !Hero->Building->GetPlacementTransform().GetRotation().Equals(Patio().GetRotation(),.01);++I)
                if(!CFInputQA::Press(Hero,EKeys::Nine))return Finish(false,TEXT("patio-rotate"));
            FString Why;const auto Pose=Hero->Building->GetPlacementTransform();
            if(!Pose.Equals(Patio(),.1) || !Hero->Building->ValidatePlacement(Pose,Why))
            {
                if(LastTime-At<1)return true;
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_BLOCKED pose=%s why=%s hint=%s"),*Pose.ToString(),*Why,*Hero->Building->GetHint());
                return Finish(false,TEXT("patio-preview"));
            }
            if(Photo(TEXT("Patio"),Aim))return true;
            if(!Hero->Building->GetHint().Contains(TEXT("超出运输站")))
            {
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_REACH unexpected=%s"),*Hero->Building->GetHint());
                return Finish(false,TEXT("post-distance-hint"));
            }
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_POST PASS heightMatters=1 outside=1"));
            if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton) || Hero->Building->IsActive() ||
               !Craft.IsValid() || !Craft->GetActorTransform().Equals(Patio(),.1) ||
               !HomeLayout::SupportsFacility(Craft->GetActorTransform(),HomeLayout::Collect(World)))
                return Finish(false,TEXT("patio-confirm"));
            Confirmed=true;Phase=3;At=LastTime;
            return true;
        }
        if(Phase==3)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Photo(TEXT("Moved"),Craft->GetActorLocation()+FVector(0,0,25)))return true;
            if(HeroTravel<1000 || Craft->CraftRecipeId!=TEXT("PlantingSeeds") || !Craft->bCraftUsesLocalStock ||
                Craft->CraftWork!=0 || !Hero->SaveProgress(TEXT("PatioMoved")))return Finish(false,TEXT("patio-save"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_MOVED PASS id=%s travel=%.1f pet=%.1f fiber=1 spend=0 modules=9 order=1"),
                *CraftId.ToString(),HeroTravel,PetTravel);
            return Finish(true,TEXT("patio-relocated"));
        }
        return Finish(false,TEXT("patio-phase"));
    }

    bool Start()
    {
        const bool Quick=FParse::Param(FCommandLine::Get(),TEXT("CFWorkshopQuickLoad"));
        FString UserDir;
        // ProjectSavedDir 带末尾分隔符，IsSamePath 不忽略它；先统一为无尾斜杠的绝对目录。
        const auto Directory=[](const FString& Path)
        {
            FString Full=FPaths::ConvertRelativePathToFull(Path);
            FPaths::NormalizeDirectoryName(Full);
            return Full;
        };
        if(PatioLife && (!Quick || Restoring))return Finish(false,TEXT("patio-requires-isolated-input"));
        if(Quick && (!Courtyard || !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir) ||
            UserDir.IsEmpty() || FPaths::IsRelative(UserDir) || FPaths::GetCleanFilename(Directory(UserDir))!=TEXT("Isolated") ||
            !FPaths::IsSamePath(Directory(FPaths::ProjectSavedDir()),Directory(UserDir/TEXT("Saved"))) ||
            FPaths::IsSamePath(Directory(UserDir),Directory(FPaths::ProjectDir())) || FParse::Param(FCommandLine::Get(),TEXT("CFSessionTest"))))
        {
            UE_LOG(LogTemp,Error,TEXT("CF_WORKSHOP_QUICK FAIL reason=isolated-directory-required"));
            FPlatformMisc::RequestExitWithStatus(false,1);
            return false;
        }
        const FString Slot=Quick?TEXT("FrontierSlot"):TEXT("SeedSupplyInput");
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        if(!Source || Source->FormatVersion<39 || Source->FormatVersion>FrontierCurrentSaveVersion || !(Quick?LoadQuickSlot():Hero->LoadProgress(Slot)))
            return Finish(false,TEXT("source-load"));
        House=Source->HomeModules;
        if(NorthPassage)
        {
            const int32 North=House.IndexOfByPredicate([](const auto& R){return R.Transform.Equals(FTransform(FVector(0,-200,-30)),.01);});
            if(House.Num()!=10 || North==INDEX_NONE || !HomeLayout::IsCanonical(House[North]))return Finish(false,TEXT("north-source"));
            NorthRecord=House[North];
            House.RemoveAt(North);
        }
        if(BenchSupply && FParse::Param(FCommandLine::Get(),TEXT("CFPatioLoad")))
        {
            const int32 DepositedCount=FParse::Param(FCommandLine::Get(),TEXT("CFPatioSupplyWait"))?3:0;
            const int32 Index=House.IndexOfByPredicate([DepositedCount](const FHomeModuleRecord& R)
            {
                return R.bUnderConstruction && R.Definition.Get() && R.Definition->Kind==EHomeModuleKind::Fence &&
                    R.ConstructionSourceKind==FConstructionSupply::WorkshopKind && R.ConstructionCrateId.IsValid() &&
                    R.PaidMaterials==0 && R.StoredItems.FindRef(Material)==DepositedCount && R.ConstructionWork==0;
            });
            if(Index==INDEX_NONE)return Finish(false,TEXT("supply-missing-frame"));
            SupplySiteId=House[Index].Id;
            House.RemoveAt(Index);
        }
        if(Restoring)
        {
            // 只把指定位置尚未交料的唯一地面工地从原屋基线分离，不能忽略其他新增模块。
            const int32 Index=House.IndexOfByPredicate([](const FHomeModuleRecord& R)
            {
                return R.bUnderConstruction && R.Definition.Get() && R.Definition->Kind==EHomeModuleKind::Floor &&
                    R.Transform.Equals(FTransform(GroundPosition()),.01) && !R.FloorId.IsValid() && R.PaidMaterials==0 &&
                    R.ConstructionWork==0 && R.StoredItems.IsEmpty() && R.ConstructionCrateId.IsValid();
            });
            if(Index==INDEX_NONE)return Finish(false,TEXT("resume-missing-floor"));
            GroundId=House[Index].Id;
            House.RemoveAt(Index);
        }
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
        if(PatioLife)return StartPatio(Source);
        if(!Bind())return Finish(false,TEXT("source-identities"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_SOURCE worker=%s farmer=%s brush=%d stone=%d material=%d fiber=%d crate=%d bag=%d house=%d"),
            *PetId.ToString(),*FarmerId.ToString(),Brush->Remaining,Stone->Remaining,Craft->CraftInventory->Count(Material),
            Craft->CraftInventory->Count(EFrontierItem::Fiber),Crate->StorageInventory->Count(Material),Hero->Inventory->Count(Material),House.Num());
        const int32 ExpectedStock=Restoring?9:Courtyard?12:0;
        if(House.Num()!=7 || Source->Facilities.Num()!=4 || (!Restoring && !HouseMatches(HomeLayout::Collect(World),ExpectedStock)))
            return Finish(false,TEXT("source-house"));
        if(Restoring)
        {
            const auto* Worker=Source->Creatures.FindByPredicate([this](const FCreatureSaveRecord& R){return R.Id==PetId;});
            if(!Worker || Worker->ConstructionModuleId!=GroundId || Worker->CargoItems.FindRef(Material)!=3 ||
                Worker->WorkSiteId.IsValid() || !Ground.IsValid() || !Ground->bUnderConstruction ||
                Ground->ConstructionCrateId!=CrateId || Ground->StorageInventory->Count(Material)!=0 ||
                Pet->WorkSite || Pet->Activity!=ECreatureActivity::Work || Pet->Construction->GetSite()!=Ground.Get() ||
                Pet->Cargo->Count()!=3 || Hero->HasDeliverySelection() ||
                !Worker->Transform.GetLocation().Equals(Pet->GetActorLocation(),.01) ||
                !Source->PlayerTransform.GetLocation().Equals(Hero->GetActorLocation(),.01) ||
                !FMath::IsNearlyEqual(Worker->Stamina,Pet->Stamina) || !FMath::IsNearlyEqual(Worker->Nutrition,Pet->Nutrition))
                return Finish(false,TEXT("resume-link"));
        }
        else if(Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest)return Finish(false,TEXT("source-rest"));
        if(Pet->bResumeWorkAfterRest || Pet->Experience!=24 ||
           Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Farmer->Experience!=44)return Finish(false,TEXT("source-assignments"));
        const bool AlreadyTaken=Courtyard || FromBlocked;
        if(Craft->CraftInventory->Count(Material)!=(AlreadyTaken?0:4) || Craft->CraftInventory->Count(EFrontierItem::Fiber)!=1 ||
            !Craft->CraftRecipeId.IsNone() || Craft->CraftWork!=0 || Hero->Inventory->Count(Material)!=(FromBlocked?12:0) || Crate->StorageInventory->Count(Material)!=ExpectedStock)
            return Finish(false,TEXT("source-inventory"));
        InitialBrush=Brush->Remaining;
        InitialStone=Stone->Remaining;
        if(!Brush->Definition || !Stone->Definition || Brush->Definition->OutputItem!=Material || Stone->Definition->OutputItem!=Material ||
            InitialBrush!=(AlreadyTaken?0:3) || InitialStone!=(AlreadyTaken?0:5))return Finish(false,TEXT("source-material-nodes"));
        for(const auto& R:Source->ResourceNodes)if(R.Id!=Brush->PersistentId && R.Id!=Stone->PersistentId)OtherResources.Add(R.Id,R.Remaining);
        Bag=Hero->Inventory->GetStacks();
        Workshop=Craft->CraftInventory->GetStacks();
        InitialHealth=Hero->Health;
        LastH=Hero->GetActorLocation();LastP=Pet->GetActorLocation();LastFarmer=Farmer->GetActorLocation();
        VelocityH=Hero->GetVelocity();VelocityP=Pet->GetVelocity();VelocityFarmer=Farmer->GetVelocity();
        At=LastTime=World->GetTimeSeconds();
        Deadline=FPlatformTime::Seconds()+(Courtyard?170:150);
        if(FromBlocked)
        {
            const auto* Worker=Source->Creatures.FindByPredicate([this](const FCreatureSaveRecord& R){return R.Id==PetId;});
            if(Courtyard || !Worker || !Worker->Transform.GetLocation().Equals(LastP,.01) ||
                !Source->PlayerTransform.GetLocation().Equals(LastH,.01) ||
                !LastH.Equals(FVector(-530.317,-431.200,40.150),.2) || !LastP.Equals(FVector(-491.739,-487.197,40.150),.2) ||
                Pet->Cargo->Count()!=0 || Farmer->Cargo->Count()!=0 || Pet->FeedingSite.IsValid())
                return Finish(false,TEXT("blocked-source"));
            Withdrawn=true;
            BlockedWorker=LastP;
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_ENTRANCE_SOURCE bag=12 crate=0 workshop=0 resting=1 distance=%.2f"),FVector::Dist2D(LastP,LastH));
        }
        if(Restoring)
        {
            if(!ConstructionMatches())return Finish(false,TEXT("resume-ledger"));
            Carried=true;Phase=25;
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_RESUME PASS carried=3 crate=9 paid=0 worker=%s crateId=%s site=%s version=%d"),
                *PetId.ToString(),*CrateId.ToString(),*GroundId.ToString(),Source->FormatVersion);
        }
        Input=NewObject<UHomeMovementProbe>(Hero);
        Input->RegisterComponent();
        return true;
    }

    bool SupplyMatches() const
    {
        const int32 Plant=InitialBrush-Brush->Remaining,Rock=InitialStone-Stone->Remaining;
        if(Plant<0 || Plant>3 || Rock<0 || Rock>5 || (Rock>0 && Plant!=3) || (FromBlocked?(Plant!=0 || Rock!=0 || !Withdrawn):(Withdrawn && Plant+Rock!=8)) ||
            (Deposited && !Withdrawn) || Pet->Cargo->Count()!=0 || Farmer->Cargo->Count()!=0 ||
            !Craft->CraftRecipeId.IsNone() || Craft->CraftWork!=0)return false;
        auto ExpectedBag=Bag,ExpectedWorkshop=Workshop;
        if(FromBlocked && Deposited)ExpectedBag.Add(Material,0);
        if(Plant+Rock>0)ExpectedBag.Add(Material,Deposited?0:Plant+Rock+(Withdrawn?4:0));
        if(Withdrawn && !FromBlocked)ExpectedWorkshop.Add(Material,0);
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

    bool CheckMovement(bool CheckFarmDuty=true)
    {
        const double Now=World->GetTimeSeconds(),Dt=Now-LastTime;
        if(!Pet.IsValid() || !Farmer.IsValid() || !Crate.IsValid() || !Craft.IsValid() || !Farm.IsValid() ||
            !Stone.IsValid() || !Brush.IsValid() || !Input.IsValid() || FPlatformTime::Seconds()>Deadline)return Finish(false,TEXT("lifetime"));
        if(!Motion(Hero,LastH,VelocityH,Dt) || !Motion(Pet.Get(),LastP,VelocityP,Dt) || !Motion(Farmer.Get(),LastFarmer,VelocityFarmer,Dt))
            return Finish(false,TEXT("motion"));
        if(!Pet->IsActorTickEnabled() || !Farmer->IsActorTickEnabled() || Pet->Health<=0 || Farmer->Health<=0 ||
            Hero->Health!=InitialHealth || (CheckFarmDuty && (Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work)) ||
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

    bool TraceEntrance()
    {
        if(!Route.IsValidIndex(Point))return false;
        const FVector Direction=(Route[Point]-LastH).GetSafeNormal2D();
        const auto* Shape=Hero->GetCapsuleComponent();
        const auto Volume=FCollisionShape::MakeCapsule(Shape->GetScaledCapsuleRadius()-.5f,Shape->GetScaledCapsuleHalfHeight()-.5f);
        FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(WorkshopEntrance),false,Hero);
        World->SweepSingleByChannel(Hit,LastH,LastH+Direction*32,FQuat::Identity,ECC_Pawn,Volume,Query);
        const double Facing=FVector::DotProduct(Direction,(LastP-LastH).GetSafeNormal2D());
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_ENTRANCE_SWEEP worker=%d actor=%s component=%s dir=%s next=%s distance=%.2f facing=%.3f hit=%.2f nutrition=%.2f stamina=%.2f"),
            Hit.GetActor()==Pet.Get(),*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*Direction.ToString(),
            *Route[Point].ToString(),FVector::Dist2D(LastP,LastH),Facing,Hit.Distance,Pet->Nutrition,Pet->Stamina);
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_ENTRANCE_PATH index=%d points=%d input=%s speed=%.1f"),
            Point,Route.Num(),*Hero->GetLastMovementInputVector().ToString(),Hero->GetVelocity().Size2D());
        for(int32 Index=Point;Index<Route.Num();++Index)
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_ENTRANCE_POINT index=%d point=%s"),Index,*Route[Index].ToString());
        return Hit.GetActor()==Pet.Get();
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
            if(FromBlocked)
            {
                if(!LastP.Equals(BlockedWorker,.2) || !Plan(FVector(-450,-400,40),8))return Finish(false,TEXT("blocked-plan"));
                // 从存档重新规划会直达下一格。先走回原失败日志中尚未经过的同一导航拐点。
                const FVector Corner(-513,-456,-40);
                auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
                FNavLocation Projected;
                if(!Nav || !Nav->ProjectPointToNavigation(Corner,Projected,FVector(20,20,40)) ||
                    !Projected.Location.Equals(Corner,2))return Finish(false,TEXT("blocked-corner"));
                if(!Route[Point].Equals(Corner,2))Route.Insert(Projected.Location,Point);
                SawContact=TraceEntrance();
                if(!SawContact)return Finish(false,TEXT("blocked-no-contact"));
                return true;
            }
            return Plan(FVector(-900,-700,40),0) || Finish(false,TEXT("west-plan"));
        }
        if(Phase==1 || Phase==2)return Gather(Brush.Get(),3,FVector(-850,-60,40));
        if(Phase==3 || Phase==4)return Gather(Stone.Get(),5,FVector(-900,-700,40));
        const int32 Status=Move();
        if(Phase==8 && !EntranceTrace && Point<Route.Num() && LastTime-ProgressAt>1)
        {
            EntranceTrace=true;
            TraceEntrance();
        }
        if(Status<0){TraceEntrance();return Finish(false,TEXT("walk"));}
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
        case 7:
            if(!Plan(FVector(-450,-400,40),8))return Finish(false,TEXT("door-plan"));
            TraceEntrance();
            return true;
        case 8:return Plan(FVector(-50,-400,100),9) || Finish(false,TEXT("inside-plan"));
        case 9:
            Face(Crate->GetActorLocation()+FVector(0,0,40));
            if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetCrate()!=Crate.Get() ||
                !CFInputQA::Press(Hero,EKeys::Right))return Finish(false,TEXT("crate-deposit"));
            Deposited=true;
            if(!SupplyMatches() || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return Finish(false,TEXT("deposit-check"));
            return Plan(FVector(-800,-400,40),10) || Finish(false,TEXT("leave-plan"));
        case 10:
            if(FromBlocked && (!SawContact || PetTravel<40 || HeroTravel<1000))return Finish(false,TEXT("blocked-incomplete"));
            if(!Deposited || (!FromBlocked && HeroTravel<2000) || !Hero->SaveProgress(TEXT("WorkshopExpansionSupplied")) ||
                !Hero->LoadProgress(TEXT("WorkshopExpansionSupplied")) || !Bind())return Finish(false,TEXT("supply-reload"));
            if(!SupplyMatches() || Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest ||
                Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Hero->Health!=InitialHealth ||
                !Hero->GetActorLocation().Equals(LastH,.01) || !Pet->GetActorLocation().Equals(LastP,.01) ||
                !Farmer->GetActorLocation().Equals(LastFarmer,.01))return Finish(false,TEXT("supply-restore"));
            if(FromBlocked)
            {
                UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_ENTRANCE PASS bag=0 crate=12 retained=1 restored=1 travel=%.1f/%.1f"),HeroTravel,PetTravel);
                return Finish(true,TEXT("blocked-to-crate"));
            }
            UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_LEDGER PASS crafted=4 gathered=8 crate=12 houseUntouched=1 brush=3 stone=5 restored=1 travel=%.1f"),HeroTravel);
            return Finish(true,TEXT("supplied-original-crate"));
        default:return Finish(false,TEXT("unexpected-phase"));
        }
    }
};

#include "PatioProductionScenario.inl"
#include "PatioAssistScenario.inl"
#include "PatioSupplyScenario.inl"
#include "PatioPickupScenario.inl"
#include "PatioPickupChecks.inl"
#include "PatioPassageScenario.inl"
#include "PatioLatchScenario.inl"
#include "PatioMealScenario.inl"
#include "PatioDoorCrewScenario.inl"
#include "PatioDuoScenario.inl"

bool PrepareExpansion(FPatioLatch* S,UWorld* World,ACFPlayerCharacter* Hero)
{
    S->World=World;S->Hero=Hero;
    S->FromBlocked=FParse::Param(FCommandLine::Get(),TEXT("CFWorkshopEntrance"));
    S->Courtyard=FParse::Param(FCommandLine::Get(),TEXT("CFWorkshopCourtyard"));
    S->PatioLife=FParse::Param(FCommandLine::Get(),TEXT("CFPatioLife"));
    S->Production=S->PatioLife && FParse::Param(FCommandLine::Get(),TEXT("CFPatioProduce"));
    S->BenchSupply=S->Production && FParse::Param(FCommandLine::Get(),TEXT("CFPatioSupply"));
    S->OneTrip=S->BenchSupply && FParse::Param(FCommandLine::Get(),TEXT("CFPatioPickup"));
    S->NorthPassage=S->BenchSupply && FParse::Param(FCommandLine::Get(),TEXT("CFPatioPassage"));
    S->Assist=S->Production && FParse::Param(FCommandLine::Get(),TEXT("CFPatioAssist"));
    S->Restoring=S->Courtyard && FParse::Param(FCommandLine::Get(),TEXT("CFWorkshopCourtyardResume"));
    S->Preview=FParse::Param(FCommandLine::Get(),TEXT("CFExpansionPreview"));
    if(S->Preview)
    {
        S->Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ExpansionPreview")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        if(!IFileManager::Get().MakeDirectory(*S->Root,true))return S->Finish(false,TEXT("preview-directory"));
        UE_LOG(LogTemp,Display,TEXT("CF_WORKSHOP_EXPANSION_PREVIEW_ROOT %s"),*S->Root);
    }
    return S->Start();
}
}

void RunWorkshopExpansionScenario(UWorld* World,ACFPlayerCharacter* Hero)
{
    if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioDuo")))
    {
        auto Duo=MakeShared<FPatioDuo>();
        if(!PrepareExpansion(&Duo.Get(),World,Hero) || !Duo->StartDuo())return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Duo](float){return Duo->TickDuo();}));
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioDoorCrew")))
    {
        auto Crew=MakeShared<FPatioDoorCrew>();
        if(!PrepareExpansion(&Crew.Get(),World,Hero) || !Crew->StartCrew())return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Crew](float){return Crew->TickCrew();}));
        return;
    }
    auto S=MakeShared<FPatioMeal>();
    if(!PrepareExpansion(&S.Get(),World,Hero))return;
    if(S->NorthPassage)
    {
        if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioMeal")))
        {
            if(!S->StartMeal())return;
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickMeal();}));
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioLatch")))
        {
            if(!S->StartLatch())return;
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickLatch();}));
            return;
        }
        if(!S->StartPassage())return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickPassage();}));
        return;
    }
    if(S->OneTrip)
    {
        if(!S->StartPickup())return;
        if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioPickupRules")))
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickPickupRules();}));
        else if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioScreen")))
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickBlockedPickup();}));
        else if(FParse::Param(FCommandLine::Get(),TEXT("CFPatioGap")))
        {
            const bool Cancel=FParse::Param(FCommandLine::Get(),TEXT("CFPatioStop"));
            const bool Late=FParse::Param(FCommandLine::Get(),TEXT("CFPatioLate"));
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S,Cancel,Late](float){return S->TickGap(Cancel,Late);}));
        }
        else FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickPickup();}));
        return;
    }
    if(S->BenchSupply)
    {
        if(!S->InitSupply())return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickSupply();}));
        return;
    }
    if (S->Assist)
    {
        if (!S->InitAssist()) return;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->TickAssist();}));
        return;
    }
    if (S->Production && !S->Init()) return;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float){return S->Production?S->TickProduction():S->PatioLife?S->PatioTick():S->Courtyard?S->YardTick():S->Tick();}));
}
