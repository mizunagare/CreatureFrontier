// 接续侧院已搬迁档；仅使用原角色、原资源、正常按键和独立槽。三段均可独立冷启。
struct FPatioProduction : FWorkshopExpansion
{
    static constexpr auto Food=EFrontierItem::Food;
    static constexpr auto Fiber=EFrontierItem::Fiber;
    static constexpr auto Seeds=EFrontierItem::Seeds;
    static FTransform Connected(){return FTransform(FRotator::ZeroRotator,FVector(0,0,5),FVector(2,1,.7));}
    TWeakObjectPtr<AWorkStation> Post,Trough;
    TWeakObjectPtr<AResourceNode> Supply;
    int32 StartSupply=0;
    bool Working=false,InTransit=false,Placed=false,Prepared=false,Stocked=false;
    bool SawGrowth=false,SawDelivery=false,SawFood=false;
    bool BlockedSource=false,HomeMeal=false,TookFood=false,SawFarmerMeal=false;
    float Progress=0,PreviousNutrition=0,PreviousFarmerNutrition=0;
    int32 PreviousMeals=0,PreviousStock=0,PreviousHarvest=0,Eaten=0,Delivered=0;
    double NextStockTrace=0;

    bool BindFoodOrder()
    {
        Post.Reset();Trough.Reset();Supply.Reset();
        for(TActorIterator<AWorkStation> It(World);It;++It)if(It->bPlayerBuilt)
        {
            if(It->RequiredSpecialty==EWorkSpecialty::Transport)Post=*It;
            if(It->RequiredSpecialty==EWorkSpecialty::Feeding)Trough=*It;
        }
        for(TActorIterator<AResourceNode> It(World);It;++It)
            if(It->PersistentId==FGuid(0xCF170000,0,0,6))Supply=*It;
        return Supply.IsValid() && Post.IsValid() && Trough.IsValid();
    }

    bool ReturnMeal()
    {
        if(Pet->WorkSite!=Post.Get() || Pet->Activity!=ECreatureActivity::Work || !Supply.IsValid() ||
           Supply->Remaining!=4 || Pet->CarriedSeeds!=0 || Craft->CraftInventory->Count(Seeds)!=0)
            return Finish(false,TEXT("return-duty"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(-700,-1130,40),20) || Finish(false,TEXT("return-west-plan"));
        }
        if(Phase>=20 && Phase<=22)
        {
            const int32 Result=Move();
            if(Result<0){TraceEntrance();return Finish(false,TEXT("return-door-walk"));}
            if(!Result)return true;
            if(Phase==20)return Plan(FVector(-450,-400,40),21) || Finish(false,TEXT("return-door-plan"));
            if(Phase==21)return Plan(FVector(-50,-400,100),22) || Finish(false,TEXT("return-inside-plan"));
            Phase=23;At=LastTime;
        }
        const FVector Aim=Trough->GetActorLocation()+FVector(0,0,30);
        Face(Aim);
        if(Phase==23)
        {
            if(Trough->StoredFood<1 || Hero->TraceFacility()!=Trough.Get())
            {
                if(LastTime-At<12)return true;
                return Finish(false,TEXT("return-trough-sight"));
            }
            if(Photo(TEXT("Pantry"),Aim))return true;
            const int32 Before=Trough->StoredFood;
            if(HeroTravel<1500 || Hero->GetActorLocation().X<=-175 || !CFInputQA::ShiftPress(Hero,EKeys::O) ||
                Hero->Inventory->Count(Food)!=1 || Trough->StoredFood!=Before-1)return Finish(false,TEXT("take-dinner"));
            TookFood=true;PreviousStock=Trough->StoredFood;
            Phase=24;At=LastTime;Photo(TEXT("Dinner"),Aim);
            return true;
        }
        if(Phase!=24 || !Ledger())return Finish(false,TEXT("return-ledger"));
        // 玩家取出一份与农工到槽进食没有固定先后。必须亲眼核对另一份被原农工吃掉才向帮工段交档。
        if(!SawFarmerMeal)
        {
            if(Eaten!=1 || LastTime-At>12){TraceProduction();return Finish(false,TEXT("return-farmer-meal"));}
            return true;
        }
        if(Eaten!=2 || Trough->StoredFood || Farm->StoredFood || Pet->CarriedFood || Pet->Experience!=27 ||
            Farmer->Experience!=47 || Farmer->WorkSite!=Farm.Get() || Farm->Crop->IsOccupied() ||
            Hero->Inventory->Count(Food)!=1)return Finish(false,TEXT("return-shared-dinner"));
        const int32 Remains=Trough->StoredFood,AtFarm=Farm->StoredFood,Hauling=Pet->CarriedFood;
        const auto PostId=Post->PersistentId,TroughId=Trough->PersistentId;
        if(!Hero->SaveProgress(TEXT("PatioDinner")) || !Hero->LoadProgress(TEXT("PatioDinner")) ||
           !Bind() || !BindFoodOrder() || PostId!=Post->PersistentId || TroughId!=Trough->PersistentId ||
           Pet->WorkSite!=Post.Get() || Farmer->WorkSite!=Farm.Get() ||
           !Hero->GetActorLocation().Equals(LastH,.1) || !LastP.Equals(Pet->GetActorLocation(),.1) ||
           Trough->StoredFood!=Remains || Farm->StoredFood!=AtFarm || Pet->CarriedFood!=Hauling ||
           Hero->Health!=InitialHealth || !Ledger())return Finish(false,TEXT("dinner-restore"));
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_DINNER PASS player=1 eaten=%d farm=%d carried=%d trough=%d restored=1 travel=%.1f"),
            Eaten,AtFarm,Hauling,Remains,HeroTravel);
        return Finish(true,TEXT("patio-dinner"));
    }

    bool Init()
    {
        BlockedSource=FParse::Param(FCommandLine::Get(),TEXT("CFPatioBlocked"));
        Working=FParse::Param(FCommandLine::Get(),TEXT("CFPatioWorking"));
        HomeMeal=FParse::Param(FCommandLine::Get(),TEXT("CFPatioHarvest"));
        InTransit=HomeMeal || FParse::Param(FCommandLine::Get(),TEXT("CFPatioSeeds"));
        if(!BindFoodOrder() || (Working && InTransit))return Finish(false,TEXT("produce-layout"));
        Placed=Prepared=Stocked=Working || InTransit || BlockedSource;
        PreviousNutrition=Pet->Nutrition;
        PreviousFarmerNutrition=Farmer->Nutrition;
        StartSupply=Supply->Remaining+(Prepared?2:0);
        Progress=Craft->CraftWork;
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_CHAIN supply=%d loc=%s post=%s trough=%s reach=%.4f near=%.4f nutrition=%.2f/%.2f stamina=%.2f/%.2f xp=%d/%d progress=%.3f carried=%d"),
            Supply->Remaining,*Supply->GetActorLocation().ToString(),*Post->GetActorLocation().ToString(),*Trough->GetActorLocation().ToString(),
            FVector::Dist(Patio().GetLocation(),Post->GetActorLocation()),FVector::Dist(Connected().GetLocation(),Post->GetActorLocation()),
            Pet->Nutrition,Farmer->Nutrition,Pet->Stamina,Farmer->Stamina,Pet->Experience,Farmer->Experience,Progress,Pet->CarriedSeeds);
        if(HomeMeal)
        {
            Delivered=1;
            PreviousStock=Trough->StoredFood;
            PreviousHarvest=Farmer->Experience-44;
            Eaten=1;
            if(StartSupply!=6 || !OldBench.Equals(Connected(),.1) || Pet->WorkSite!=Post.Get() ||
                Pet->Activity!=ECreatureActivity::Work || PreviousStock<1 || Pet->Experience!=26 ||
                Pet->CarriedSeeds || Pet->CarriedFood || !Ledger())return Finish(false,TEXT("harvest-source"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_COLD_HARVEST PASS food=%d farm=%d harvested=%d"),PreviousStock,Farm->StoredFood,PreviousHarvest);
            return true;
        }
        if(StartSupply!=6 || !OldBench.Equals(Placed?Connected():Patio(),.1) || Farm->StoredFood!=0 || Farm->Crop->IsOccupied() ||
           Trough->StoredFood!=0 || Farmer->Experience!=44 || Pet->Experience!=(InTransit?25:24) ||
           Hero->Inventory->Count(Material)!=0 || InitialFood!=0 || Craft->CraftInventory->Count(Seeds)!=0 || Pet->CarriedSeeds!=(InTransit?3:0) ||
           Pet->CarriedFood || !Post->GetActorLocation().Equals(FVector(0,-900,-15),.1) ||
           (Placed?(Pet->Activity!=ECreatureActivity::Work || Pet->WorkSite!=(InTransit?Post.Get():Craft.Get())):
              (Pet->Activity!=ECreatureActivity::Follow || Pet->WorkSite)) ||
           (Working?(Progress<2 || Progress>=8):Progress!=0))return Finish(false,TEXT("produce-start"));
        if(BlockedSource && (!LastP.Equals(FVector(438.011,39.231,40.15),.15) ||
           !LastH.Equals(FVector(259.856,29.081,40.15),.15)))return Finish(false,TEXT("blocked-identities"));
        if(BlockedSource)UE_LOG(LogTemp,Display,TEXT("CF_PATIO_BLOCKED_SOURCE PASS distance=%.2f progress=0"),Pet->GetDistanceTo(Craft.Get()));
        if(Working)UE_LOG(LogTemp,Display,TEXT("CF_PATIO_COLD_WORK PASS work=%.3f xp=24"),Progress);
        if(InTransit)UE_LOG(LogTemp,Display,TEXT("CF_PATIO_COLD_SEEDS PASS seeds=3 xp=25"));
        return true;
    }
    // 食物可被运输者直接吃掉，也可在送到食槽后被另一只伙伴吃掉。用饱食变化和货物来源双向核实。
    bool CountMeals()
    {
        const float CourierGain=Pet->Nutrition-PreviousNutrition;
        const float FarmerGain=Farmer->Nutrition-PreviousFarmerNutrition;
        const int32 Fresh=Farmer->Experience-44-PreviousHarvest;
        if(CourierGain>0 || FarmerGain>0)
        {
            if((CourierGain>0 && !FMath::IsNearlyEqual(CourierGain,35.f,.2f)) ||
               (FarmerGain>0 && !FMath::IsNearlyEqual(FarmerGain,35.f,.2f)) || !InTransit)return false;
            const int32 Meals=int32(CourierGain>0)+int32(FarmerGain>0);
            if(PreviousMeals+PreviousStock+Fresh<Meals || (FarmerGain>0 && PreviousStock<1))return false;
            if(HomeMeal && FarmerGain>0)
            {
                if(SawFarmerMeal || Farmer->GetDistanceTo(Trough.Get())>220 || Farmer->AutoFeedCooldown<=0 ||
                    Trough->StoredFood!=PreviousStock-1)return false;
                SawFarmerMeal=true;
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_FARMER_MEAL PASS afterTake=%d previous=%d stock=%d gain=%.2f"),
                    int32(TookFood),PreviousStock,Trough->StoredFood,FarmerGain);
            }
            Eaten+=Meals;
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_MEAL PASS carrier=%.2f->%.2f farmer=%.2f->%.2f previousCarry=%d previousTrough=%d eaten=%d"),
                PreviousNutrition,Pet->Nutrition,PreviousFarmerNutrition,Farmer->Nutrition,PreviousMeals,PreviousStock,Eaten);
        }
        if(Trough->StoredFood>PreviousStock)
        {
            if(!InTransit || PreviousMeals<Trough->StoredFood-PreviousStock)return false;
            ++Delivered;
        }
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        PreviousMeals=Pet->CarriedFood;PreviousStock=Trough->StoredFood;PreviousHarvest=Farmer->Experience-44;
        return true;
    }

    bool Ledger() const
    {
        const int32 Taken=StartSupply-Supply->Remaining;
        const bool Made=Craft->CraftRecipeId.IsNone();
        const int32 Harvested=Farmer->Experience-44;
        const int32 Growing=Farm->Crop->Seeds+(Farm->Crop->bPlanted?1:0);
        const auto* Stock=Craft->CraftInventory.Get();
        if(Taken<0 || Taken>2 || (Prepared && Taken!=2) || Hero->Inventory->Count(Material)!=(Prepared?0:Taken) ||
           Hero->Inventory->Count(Food)!=((Prepared && !Stocked) || TookFood?1:0) || Hero->Inventory->Count(Seeds) || Hero->Inventory->Count(Fiber) ||
           Crate->StorageInventory->Count(Material) || Crate->StorageInventory->Count(Seeds) ||
           Farmer->Cargo->Count() || Pet->Cargo->Count() || Farmer->CarriedFood || Farmer->CarriedSeeds ||
           Stock->Count(Material) || Stock->Count(Fiber)!=(Made?0:1) || Stock->Count(Food)!=(Stocked && !Made?1:0) ||
           Pet->Experience!=(Made?25+Delivered:24) || (Made?(!Stocked || Craft->CraftWork!=0):
              (!Craft->bCraftUsesLocalStock || Craft->CraftRecipeId!=TEXT("PlantingSeeds") || Craft->CraftWork<Progress)) ||
           Harvested<0 || Harvested>3 || Stock->Count(Seeds)+Pet->CarriedSeeds+Growing+Harvested!=(Made?3:0) ||
           Farm->StoredFood+Pet->CarriedFood+Trough->StoredFood+Eaten+int32(TookFood)!=Harvested || (Pet->CarriedFood && Pet->CarriedSeeds) ||
           !HouseMatches(HomeLayout::Collect(World),0) || !Craft->GetActorTransform().Equals(Placed?Connected():Patio(),.1))return false;
        for(const auto& Entry:Bag)
            if(Entry.Key!=Food && Entry.Key!=Material && Hero->Inventory->Count(Entry.Key)!=Entry.Value)return false;
        return true;
    }
    void TraceProduction() const
    {
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_STATE phase=%d supply=%d bag=%d/%d stock=%d/%d/%d work=%.2f job=%s carry=%d/%d crop=%d/%d/%.2f food=%d/%d xp=%d/%d pet=%s nutrition=%.2f/%.2f"),
            Phase,Supply->Remaining,Hero->Inventory->Count(Material),Hero->Inventory->Count(Food),
            Craft->CraftInventory->Count(Fiber),Craft->CraftInventory->Count(Food),Craft->CraftInventory->Count(Seeds),
            Craft->CraftWork,*GetNameSafe(Pet->WorkSite.Get()),Pet->CarriedSeeds,Pet->CarriedFood,Farm->Crop->Seeds,
            Farm->Crop->bPlanted,Farm->Crop->GrowthWork,Farm->StoredFood,Trough->StoredFood,Pet->Experience,Farmer->Experience,
            *LastP.ToString(),Pet->Nutrition,Farmer->Nutrition);
    }

    bool ConnectBench()
    {
        const FVector Aim=Connected().GetLocation()-FVector(0,0,35);
        Face(Aim);Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
        const FTransform Pose=Hero->Building->GetPlacementTransform();
        FString Reason;
        const FString Hint=Hero->Building->GetHint();
        if(!Pose.Equals(Connected(),.1) || !Hero->Building->ValidatePlacement(Pose,Reason) || !Hint.Contains(TEXT("仍需派工并留路")))
        {
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_CONNECT pose=%s reason=%s hint=%s"),*Pose.ToString(),*Reason,*Hint);
            return Finish(false,TEXT("produce-preview"));
        }
        if(Photo(TEXT("Inside"),Aim))return true;
        if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton) || Hero->Building->IsActive() ||
           !Craft.IsValid() || !Craft->GetActorTransform().Equals(Connected(),.1) ||
           !HomeLayout::SupportsFacility(Craft->GetActorTransform(),HomeLayout::Collect(World)) ||
           Craft->GetDistanceTo(Post.Get())>1000)return Finish(false,TEXT("produce-confirm"));
        Placed=true;Phase=2;At=LastTime;
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_CONNECTED PASS before=%.4f now=%.4f order=1 sameBench=1"),
            FVector::Dist(Patio().GetLocation(),Post->GetActorLocation()),Craft->GetDistanceTo(Post.Get()));
        return true;
    }

    bool FeedWorkshop()
    {
        const FVector Aim=Craft->GetActorLocation()+FVector(0,0,25);
        Face(Aim);
        if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::Three) ||
           Hero->Inventory->Count(Material)!=0 || Hero->Inventory->Count(Food)!=1)return Finish(false,TEXT("cook"));
        Prepared=true;
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
           Hero->Storage->GetWorkshop()!=Craft.Get())return Finish(false,TEXT("open-stock"));
        for(int32 I=0;I<static_cast<int32>(Food);++I)
            if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("select-food"));
        if(!CFInputQA::Press(Hero,EKeys::Enter) || Hero->Inventory->Count(Food)!=0 ||
           Craft->CraftInventory->Count(Food)!=1)return Finish(false,TEXT("stock-food"));
        Stocked=true;Phase=6;At=LastTime;
        UE_LOG(LogTemp,Display,TEXT("CF_PATIO_STOCK PASS gathered=2 food=1 fiber=1 material=0"));
        Photo(TEXT("Stocked"),Aim);
        return true;
    }
    bool TickProduction()
    {
        if(!CheckMovement())return false;
        if(!Post.IsValid() || !Trough.IsValid() || !Supply.IsValid() || !CheckPatio())return Finish(false,TEXT("production-world"));
        if(!CountMeals() || !Ledger()){TraceProduction();return Finish(false,TEXT("production-ledger"));}
        if(LastTime>=NextStockTrace){NextStockTrace=LastTime+3;TraceProduction();}
        if(!Craft->CraftRecipeId.IsNone())Progress=Craft->CraftWork;
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(HomeMeal)return ReturnMeal();
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Working || InTransit || BlockedSource){Phase=InTransit?10:8;At=LastTime;return true;}
            if(!LiftBench())return Finish(false,TEXT("cold-lift"));
            Phase=1;
        }
        if(Phase==1)return ConnectBench();
        if(Phase==2)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(600,-1200,40),3) || Finish(false,TEXT("supply-plan"));
        }
        if(Phase==3 || Phase==5 || Phase==9 || Phase==13)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("production-walk"));}
            if(R==0)return true;
            if(Phase==13)return FeedWorkshop();
            if(Phase==5)
            {
                Face(Craft->GetActorLocation()+FVector(0,0,25));
                if(Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())<=300 ||
                    !CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::Down) || !CFInputQA::Press(Hero,EKeys::E) ||
                    !Hero->IsBackpackOpen() || Hero->Storage->IsOpen() || Hero->GetBackpackRecipe()!=1 ||
                    !Hero->Feedback.Contains(TEXT("3米内")))return Finish(false,TEXT("too-far-access"));
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_ACCESS PASS distance=%.3f retained=1 reason=1"),Hero->GetDistanceTo(Craft.Get()));
                Phase=12;Photo(TEXT("TooFar"),Craft->GetActorLocation()+FVector(0,0,25));
                return true;
            }
            if(Phase==9)
            {
                Face(Post->GetActorLocation()+FVector(0,0,25));
                if(Hero->TraceFacility()!=Post.Get() || !Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                   !CFInputQA::Press(Hero,EKeys::E) || Pet->WorkSite!=Post.Get())return Finish(false,TEXT("post-assign"));
                Phase=10;At=LastTime;
                return true;
            }
            Face(Supply->GetActorLocation());
            if(Hero->TraceResource()!=Supply.Get() || !CFInputQA::Press(Hero,EKeys::M) || !Hero->Gathering->IsGathering())
                return Finish(false,TEXT("produce-gather"));
            Phase=4;At=LastTime;return true;
        }
        if(Phase==12)
        {
            if(!CFInputQA::Press(Hero,EKeys::C) || !Plan(FVector(250,30,40),13))return Finish(false,TEXT("closer-plan"));
            return true;
        }
        if(Phase==4)
        {
            Face(Supply->GetActorLocation());
            if(Hero->Inventory->Count(Material)<2)
            {
                if(!Hero->Gathering->IsGathering() || LastTime-At>15)return Finish(false,TEXT("produce-harvest"));
                return true;
            }
            if(!CFInputQA::Release(Hero,EKeys::M) || !Plan(FVector(355,30,50),5))return Finish(false,TEXT("bench-return"));
            return true;
        }
        if(Phase==6)
        {
            if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return Finish(false,TEXT("stock-close"));
            Phase=7;At=LastTime;
        }
        if(Phase==7)
        {
            Face(Pet->GetActorLocation());
            if(Hero->TraceCreature()!=Pet.Get() && LastTime-At<5)return true;
            if(!ChooseWorker())return Finish(false,TEXT("production-select"));
            Face(Craft->GetActorLocation()+FVector(0,0,25));
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Work)return Finish(false,TEXT("production-assign"));
            Phase=8;At=LastTime;return true;
        }
        if(Phase==8)
        {
            if(LastTime-At>60)return Finish(false,TEXT("seed-work-time"));
            if(!Working)
            {
                if(Craft->CraftRecipeId.IsNone())return Finish(false,TEXT("work-checkpoint-missed"));
                if(Craft->CraftWork<2)return true;
                if(Photo(TEXT("Working"),Craft->GetActorLocation()+FVector(0,0,25)))return true;
                if(Craft->CraftWork>=8 || (BlockedSource?(HeroTravel>1 || PetTravel<200):(HeroTravel<2000 || PetTravel<1200)) || !Hero->SaveProgress(TEXT("PatioWorking")))
                    return Finish(false,TEXT("save-producing"));
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_WORKING PASS progress=%.3f travel=%.1f/%.1f xp=24"),Craft->CraftWork,HeroTravel,PetTravel);
                return Finish(true,TEXT("patio-working"));
            }
            if(!Craft->CraftRecipeId.IsNone())return true;
            if(Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest || Craft->CraftInventory->Count(Seeds)!=3)
                return Finish(false,TEXT("work-settlement"));
            if(Photo(TEXT("Produced"),Craft->GetActorLocation()+FVector(0,0,25)))return true;
            if(!ChooseWorker() || !Plan(FVector(270,-860,40),9))return Finish(false,TEXT("post-plan"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_MADE PASS seeds=3 xp=25 rest=1"));
            return true;
        }
        if(Phase==10)
        {
            if(Pet->WorkSite!=Post.Get() || LastTime-At>95)return Finish(false,TEXT("post-transport"));
            if(!InTransit)
            {
                if(!Pet->CarriedSeeds)return true;
                if(Pet->CarriedSeeds!=3 || HeroTravel<650 || !Hero->SaveProgress(TEXT("PatioSeeds")))
                    return Finish(false,TEXT("post-seeds-save"));
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_TAKEN PASS seeds=3 travel=%.1f/%.1f"),HeroTravel,PetTravel);
                Phase=11;
                Photo(TEXT("Sending"),Post->GetActorLocation());
                return true;
            }
            if(Pet->CarriedSeeds==0 && !SawDelivery)
            {
                if(Farm->Crop->Seeds+(Farm->Crop->bPlanted?1:0)!=3 || PetTravel<400)return Finish(false,TEXT("receive-three"));
                SawDelivery=true;
                UE_LOG(LogTemp,Display,TEXT("CF_PATIO_SOWN PASS delivered=3 travel=%.1f"),PetTravel);
            }
            if(SawDelivery && Farm->Crop->GrowthWork>0 && !SawGrowth)
            {
                SawGrowth=true;Photo(TEXT("Growing"),Farm->GetActorLocation()+FVector(0,0,35));
                return true;
            }
            if(Pet->CarriedFood>0)SawFood=true;
            if(Trough->StoredFood<1)return true;
            if(!SawDelivery || !SawFood || !SawGrowth || Eaten!=1 || Delivered!=1 || Farmer->Experience<45 || PetTravel<1000 ||
                !Hero->SaveProgress(TEXT("PatioHarvest")))return Finish(false,TEXT("first-harvest"));
            UE_LOG(LogTemp,Display,TEXT("CF_PATIO_HARVEST PASS delivered=%d farm=%d reserve=%d growth=%.2f travel=%.1f xp=%d/%d"),
                Trough->StoredFood,Farm->StoredFood,Farm->Crop->Seeds,Farm->Crop->GrowthWork,PetTravel,Pet->Experience,Farmer->Experience);
            return Finish(true,TEXT("patio-harvest"));
        }
        if(Phase==11)return Finish(true,TEXT("patio-seeds"));
        return Finish(false,TEXT("produce-phase"));
    }
};
