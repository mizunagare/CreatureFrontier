// 从正常补料后的侧院继续，原东栅栏属于十件已付费模块，不能还原成待建架。
// 第一份在采集点、两份在回程、交台后加工均分别冷启动，不写角色或节点数值。
struct FPatioPickup : FPatioSupply
{
    bool One=false,Loaded=false;
    int32 FirstXP=0,Picked=0;
    double LastDrop=0;
    FVector StartPoint;
    static FVector ByTable(){return FVector(-350,5,40);}
    bool OnOrder() const
    {
        return Pet->Cargo->IsPickup() && Pet->Cargo->HasOrder() && Pet->GetFieldResource()==Reed.Get() &&
            Pet->Cargo->GetDestination()==Craft.Get() && !Pet->WorkSite && !Pet->GetCraftReturnPost() &&
            UCompanionCargoComponent::Collector(Craft.Get())==Pet.Get() &&
            (Pet->Activity==ECreatureActivity::Work || (Pet->Activity==ECreatureActivity::Rest && Pet->bResumeWorkAfterRest));
    }

    bool StartPickup()
    {
        One=FParse::Param(FCommandLine::Get(),TEXT("CFPatioOne"));
        Loaded=FParse::Param(FCommandLine::Get(),TEXT("CFPatioLoaded"));
        Picked=Loaded?2:One?1:0;
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Table=Source?Source->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;}):nullptr;
        const auto* East=House.FindByPredicate([](const auto& R){return R.Transform.Equals(TargetFence(),.1) &&
            R.Definition.Get() && R.Definition->Kind==EHomeModuleKind::Fence;});
        if(!BindSupply() || !East || East->FloorId!=GroundId || East->PaidMaterials!=4 || !Worker || !Table ||
            Hero->HasDeliverySelection() || !Source->PlayerTransform.GetLocation().Equals(LastH,.1) ||
            !Worker->Transform.GetLocation().Equals(LastP,.1) || !FMath::IsNearlyEqual(Worker->Nutrition,Pet->Nutrition) ||
            !FMath::IsNearlyEqual(Worker->Stamina,Pet->Stamina) || !OldBench.Equals(Connected(),.1) ||
            InitialFood || Hero->Inventory->Count(Fiber) || Hero->Inventory->Count(Material) || Hero->Inventory->Count(Seeds) ||
            Pet->Experience!=Worker->Experience || Pet->Experience<30+Picked || Pet->Experience>32+Picked ||
            Farmer->Experience!=50 || Trough->StoredFood>3 || Craft->CraftInventory->Count(Material)!=1 ||
            Craft->CraftInventory->Count(Fiber) || Craft->CraftWork || !KeptOrder() || Pet->WorkSite ||
            Reed->Remaining!=7-Picked || Pet->Cargo->Count()!=Picked || Pet->CargoInventory->Count(Fiber)!=Picked)
            return Finish(false,TEXT("pickup-source"));
        if(Picked)
        {
            if(!OnOrder() || Pet->Cargo->IsReturning()!=Loaded || Worker->PickupLimit!=2 || Worker->PickupRecipe!=TEXT("WeaveSupplies") ||
                Table->CraftRevision!=4 || Table->CraftCollectorId!=PetId || Worker->DeliveryWorkshopId!=CraftId ||
                Worker->FieldResourceId!=Reed->PersistentId || Worker->bReturningCargo!=Loaded || Pet->Activity!=ECreatureActivity::Work)
                return Finish(false,TEXT("pickup-link"));
        }
        else if(Pet->Activity!=ECreatureActivity::Follow || Pet->GetFieldResource() || Pet->Cargo->HasOrder() ||
            Worker->PickupLimit || !Worker->PickupRecipe.IsNone() || Table->CraftRevision!=2 || Table->CraftCollectorId.IsValid())
            return Finish(false,TEXT("pickup-free"));
        FirstXP=Pet->Experience-Picked;
        StartPoint=LastP;
        InTransit=true;PreviousStock=Trough->StoredFood;Eaten=3-PreviousStock;
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        PreviousHarvest=6;
        Phase=Loaded?8:One?7:0;
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_LOAD PASS count=%d returning=%d revision=%d xp=%d brush=%d reed=%d stock=%d"),
            Picked,Loaded,Table->CraftRevision,FirstXP,Brush->Remaining,Reed->Remaining,PreviousStock);
        return true;
    }

    bool PickupLedger()
    {
        if(!Reed.IsValid() || !Trough.IsValid() || !Post.IsValid() || !Supply.IsValid() || !CheckPatio() ||
            !OriginalHome() || !CountMeals() || Pet->Construction->GetSite() || Pet->CarriedFood || Pet->CarriedSeeds ||
            Pet->GetCraftReturnPost() || Farmer->Cargo->Count() || Farmer->CarriedFood || Farmer->CarriedSeeds ||
            Farmer->Experience!=50 || Farm->Crop->IsOccupied() || Farm->StoredFood || Trough->StoredFood+Eaten!=3 ||
            Delivered || Supply->Remaining!=4 || Brush->Remaining!=22 || !Craft->GetActorTransform().Equals(Connected(),.1) ||
            !Hero->Inventory->GetStacks().OrderIndependentCompareEqual(Bag))return false;
        const int32 TakenNow=7-Reed->Remaining;
        const int32 Held=Pet->CargoInventory->Count(Fiber);
        const int32 Stock=Craft->CraftInventory->Count(Fiber);
        const bool Woven=Craft->CraftRecipeId.IsNone();
        if(TakenNow<Picked || TakenNow>Picked+1 || TakenNow>2 || Held!=Pet->Cargo->Count() || TakenNow!=Held+Stock+2*int32(Woven) ||
            Pet->Experience!=FirstXP+TakenNow+int32(Woven) || Craft->CraftInventory->Count(Material)!=(Woven?4:1) ||
            Craft->CraftInventory->Count(Food) || Craft->CraftInventory->Count(Seeds) || Craft->GetCraftHelper() ||
            (!Woven && (Craft->CraftRecipeId!=TEXT("WeaveSupplies") || !Craft->bCraftUsesLocalStock)) ||
            (Woven && (Phase<13 || Craft->bCraftUsesLocalStock || Craft->CraftWork)) ||
            (Phase<13 && Craft->CraftWork))return false;
        if(TakenNow>Picked)
        {
            if(!OnOrder() || Pet->GetDistanceTo(Reed.Get())>221 || !Reed->CanReach(Pet.Get(),220) || Held!=TakenNow ||
                Stock || Pet->Activity!=ECreatureActivity::Work)return false;
            Picked=TakenNow;
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_HARVEST PASS taken=%d held=%d reed=%d xp=%d distance=%.1f"),
                TakenNow,Held,Reed->Remaining,Pet->Experience,Pet->GetDistanceTo(Reed.Get()));
        }
        return true;
    }

    bool ToRiver()
    {
        if(Phase<6 && (Pet->Activity!=ECreatureActivity::Follow || Pet->Cargo->HasOrder() || Picked || Pet->WorkSite ||
            Pet->GetFieldResource() || LastTime-At>60))return Finish(false,TEXT("pickup-approach"));
        if(Phase==0)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!ChooseWorker())return Finish(false,TEXT("pickup-select"));
            return Plan(FVector(-695,10,40),1) || Finish(false,TEXT("pickup-corner"));
        }
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Phase==1 || Phase==2 || Phase==4)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("pickup-walk"));}
            if(!R)return true;
            if(Phase==1)return Plan(ByTable(),2) || Finish(false,TEXT("pickup-table"));
            if(Phase==2)
            {
                Face(TableAim());
                if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) || Hero->GetDeliveryWorkshop()!=Craft.Get() ||
                    !Craft->CraftStatus().Contains(TEXT("2 纤维")))return Finish(false,TEXT("pickup-v"));
                Phase=3;Photo(TEXT("MissingFiber"),TableAim());
                return true;
            }
            Phase=5;At=LastTime;
        }
        if(Phase==3)return Plan(Reed->GetActorLocation()+FVector(150,-160,40),4) || Finish(false,TEXT("pickup-river"));
        if(Phase==5)
        {
            Face(Reed->GetActorLocation());
            if(Hero->TraceResource()!=Reed.Get())
                return LastTime-At<6 || Finish(false,TEXT("pickup-sight"));
            if(Photo(TEXT("RiverOrder"),Reed->GetActorLocation()))return true;
            if(HeroTravel<1800 || !Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                !CFInputQA::ShiftPress(Hero,EKeys::E) || !OnOrder() || !Hero->Feedback.Contains(TEXT("最多2份纤维")) ||
                !Pet->Cargo->Status().Contains(TEXT("单趟备料 0/2")))return Finish(false,TEXT("pickup-assign"));
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_ASSIGN PASS single=1 selected=1 limit=2 held=0 farmer=1 walk=%.1f"),HeroTravel);
            Phase=6;At=LastTime;Photo(TEXT("Ordered"),Reed->GetActorLocation());
            return true;
        }
        if(!OnOrder() || LastTime-At>40 || Pet->Cargo->IsReturning())return Finish(false,TEXT("pickup-first"));
        if(!Picked)return true;
        if(Picked!=1 || !Hero->SaveProgress(TEXT("PatioOne")))return Finish(false,TEXT("pickup-first-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_ONE PASS cargo=1 reed=6 table=0 returning=0"));
        return Finish(true,TEXT("patio-one"));
    }

    bool ReturnBatch()
    {
        if(!OnOrder() || LastTime-At>45 || HeroTravel>20 || Craft->CraftInventory->Count(Fiber))
            return Finish(false,TEXT("pickup-return"));
        if(Picked==1)
        {
            if(Pet->Cargo->IsReturning())return Finish(false,TEXT("pickup-short"));
            Photo(TEXT("FirstFiber"),LastP);
            return true;
        }
        if(Picked!=2 || Pet->Cargo->Count()!=2)return Finish(false,TEXT("pickup-load"));
        if(!Pet->Cargo->IsReturning() || FVector::Dist2D(StartPoint,LastP)<130)return true;
        if(Photo(TEXT("OnRoad"),LastP) || FPlatformTime::Seconds()<ShotUntil)return true;
        Face(LastP);
        if(Pet->GetDistanceTo(Craft.Get())<1000 || PetTravel<130 || !Hero->SaveProgress(TEXT("PatioCollected")))
            return Finish(false,TEXT("pickup-route-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_ROAD PASS cargo=2 reed=5 table=0 returning=1 walked=%.1f distance=%.1f"),
            PetTravel,Pet->GetDistanceTo(Craft.Get()));
        return Finish(true,TEXT("patio-collected"));
    }

    bool ToWorkshop()
    {
        if(LastTime-At>100)return Finish(false,TEXT("pickup-bench-time"));
        if(!LastDrop && Craft->CraftInventory->Count(Fiber)==2)
        {
            if(Pet->Cargo->Count() || Pet->Cargo->HasOrder() || Pet->GetFieldResource() || Pet->WorkSite ||
                Pet->Activity!=ECreatureActivity::Follow || Pet->GetDistanceTo(Craft.Get())>221 ||
                PetTravel<800 || !Craft->ReadyCraftRecipe(Hero) || UCompanionCargoComponent::Collector(Craft.Get()))
                return Finish(false,TEXT("pickup-drop"));
            LastDrop=LastTime;
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_DROP PASS cargo=0 fiber=2 material=1 follow=1 order=1 travel=%.1f distance=%.1f"),
                PetTravel,Pet->GetDistanceTo(Craft.Get()));
        }
        if(!LastDrop && (!OnOrder() || !Pet->Cargo->IsReturning() || Pet->Cargo->Count()!=2))
            return Finish(false,TEXT("pickup-road-job"));
        if(LastDrop && Phase<13 && (Pet->Activity!=ECreatureActivity::Follow || Pet->GetFieldResource() ||
            Pet->Cargo->HasOrder() || Pet->WorkSite || Craft->CraftInventory->Count(Fiber)!=2))
            return Finish(false,TEXT("pickup-repeat"));
        if(Phase==8)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(-700,540,40),9) || Finish(false,TEXT("pickup-path-home"));
        }
        if(Phase==9 || Phase==10 || Phase==11)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("pickup-home-walk"));}
            if(!R)return true;
            if(Phase==9)return Plan(FVector(-695,10,40),10) || Finish(false,TEXT("pickup-home-corner"));
            if(Phase==10)return Plan(ByTable(),11) || Finish(false,TEXT("pickup-home-table"));
            Phase=12;
        }
        if(Phase==12)
        {
            Face(TableAim());
            if(!LastDrop || LastTime-LastDrop<2)return true;
            if(Photo(TEXT("ReadyAgain"),TableAim()) || FPlatformTime::Seconds()<ShotUntil)return true;
            Face(LastP);
            if(Hero->TraceCreature()!=Pet.Get() || Hero->GetDistanceTo(Pet.Get())>500)return true;
            if(!ChooseWorker())return Finish(false,TEXT("pickup-choose"));
            Face(TableAim());
            if(HeroTravel<1500 || Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Work || !Craft->ReadyCraftRecipe(Hero))
                return Finish(false,TEXT("pickup-work"));
            Phase=13;At=LastTime;
            return true;
        }

        if(Phase==13)
        {
            if(Pet->WorkSite!=Craft.Get() || Pet->Cargo->Count() || Pet->GetFieldResource() ||
                Pet->Cargo->HasOrder() || LastTime-At>65)return Finish(false,TEXT("pickup-worker"));
            if(!Craft->CraftRecipeId.IsNone())
            {
                if(Craft->CraftWork<WorkBefore || Craft->CraftInventory->Count(Fiber)!=2)return Finish(false,TEXT("pickup-craft"));
                WorkBefore=Craft->CraftWork;
                if(WorkBefore>2)Photo(TEXT("SecondWeave"),TableAim());
                return true;
            }
            if(WorkBefore<7 || Pet->Activity!=ECreatureActivity::Rest || Pet->bResumeWorkAfterRest ||
                Pet->Experience!=FirstXP+3 || Craft->CraftInventory->Count(Material)!=4 ||
                FConstructionSupply::Inspect(Craft.Get()).Available()!=4 || Craft->CraftInventory->Count(Fiber))
                return Finish(false,TEXT("pickup-done"));
            Photo(TEXT("WovenAgain"),TableAim());
            Phase=14;At=LastTime;
            return true;
        }
        if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(!Hero->SaveProgress(TEXT("PatioWoven")) || !Hero->LoadProgress(TEXT("PatioWoven")) || !Bind() ||
            !BindSupply() || !LastP.Equals(Pet->GetActorLocation(),.1) || !LastH.Equals(Hero->GetActorLocation(),.1) ||
            !LastFarmer.Equals(Farmer->GetActorLocation(),.1) || Pet->WorkSite!=Craft.Get() ||
            Pet->Activity!=ECreatureActivity::Rest || Pet->bResumeWorkAfterRest || Pet->Cargo->HasOrder() ||
            Pet->GetFieldResource() || !PickupLedger() || !Craft->CraftRecipeId.IsNone())return Finish(false,TEXT("pickup-final"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_WOVEN PASS stock=4 cargo=0 fiber=0 reed=5 xpGain=3 resting=1 house=10 restored=1 walked=%.1f/%.1f"),
            HeroTravel,PetTravel);
        return Finish(true,TEXT("patio-woven"));
    }

    bool TickPickup()
    {
        if(!CheckMovement())return false;
        if(!PickupLedger())return Finish(false,TEXT("pickup-ledger"));
        if(LastTime>=NextStockTrace)
        {
            NextStockTrace=LastTime+3;
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_TRACE phase=%d held=%d table=%d reed=%d travel=%.1f stamina=%.2f nutrition=%.2f work=%.2f meal=%d job=%s"),
                Phase,Pet->Cargo->Count(),Craft->CraftInventory->Count(Fiber),Reed->Remaining,PetTravel,Pet->Stamina,Pet->Nutrition,
                Craft->CraftWork,Pet->FeedingSite.IsValid(),*Pet->Cargo->Status());
        }
        return Loaded?ToWorkshop():One?ReturnBatch():ToRiver();
    }
};
