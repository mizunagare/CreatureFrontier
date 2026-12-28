    // FPatioDuo 内的种植分支。只通过按键和实走推进；只有 GuardFarm 在隔离进程造拒绝条件。
    bool SawSprout=false,UsedSide=false;
    bool GuardFarm()
    {
        if(!AtFarm() || !Hero->IsCommandTarget(Farmer.Get()) || Hero->IsCommandTarget(Pet.Get()) ||
            Hero->GetDeliveryWorkshop()!=Craft.Get())return Finish(false,TEXT("guard-ready"));
        // 仅拒绝路径的隔离夹具。同一帧恢复原值，不能将其用作生产或演示档的物资。
        for(int32 I=0;I<3;++I)
        {
            Farm->Crop->Seeds=int32(I==0);
            Farm->Crop->bPlanted=I==1;
            Farm->StoredFood=int32(I==2);
            Hero->Feedback.Reset();
            const bool Rejected=!Farmer->Cargo->CanBorrowFarmer() && CFInputQA::ShiftPress(Hero,EKeys::E) &&
                Hero->Feedback.Contains(TEXT("须在空圃待命")) && AssignedFarm() && BoundWorker() &&
                Farm->Crop->Seeds==int32(I==0) && Farm->Crop->bPlanted==(I==1) && Farm->StoredFood==int32(I==2);
            Farm->Crop->Seeds=0;Farm->Crop->bPlanted=false;Farm->StoredFood=0;
            if(!Rejected || !Accounts() || !AtFarm() || !WaitingForTrip())return Finish(false,TEXT("guard-shift"));
        }
        if(!Hero->SaveProgress(TEXT("PatioFarmGuard")))return Finish(false,TEXT("guard-write"));
        UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_GUARD PASS seed=1 planted=1 food=1 unchanged=1"));
        return Finish(true,TEXT("garden-guard"));
    }
    float LastGrowth=0;
    FVector FarmAim()const{return Farm->GetActorLocation()+FVector(0,0,25);}
    bool GoGarden(const FVector& Goal,int32 Next)
    {
        // 普通走速。慢行仅用于精确停靠，通过松开实际绑定按键切回正常速度。
        return Plan(Goal,Next) && CFInputQA::Release(Hero,EKeys::LeftShift);
    }

    bool MakeFarmSeed()
    {
        if(!WaitingForTrip() || !AtFarm() || LastTime-At>50)return Finish(false,TEXT("garden-prepare"));
        if(Phase==40 || Phase==41 || Phase==43)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("garden-walk"));
            if(!R)return true;
            if(Phase!=43)
            {
                Face(Reed->GetActorLocation());
                if(Hero->TraceResource()!=Reed.Get() || !Reed->CanReach(Hero,300))
                {
                    if(UsedSide || !StepBesideReed(41))return Finish(false,TEXT("garden-reed-view"));
                    UsedSide=true;return true;
                }
                if(!CFInputQA::Press(Hero,EKeys::M) || !Hero->Gathering->IsGathering() ||
                    !CFInputQA::Release(Hero,EKeys::M))return Finish(false,TEXT("garden-fiber"));
                Garden.FiberTaken=1;
                if(!Accounts() || HeroTravel<1500)return Finish(false,TEXT("garden-fiber-book"));
                Phase=42;Photo(TEXT("FarmFiber"),Reed->GetActorLocation());return true;
            }
            Face(BenchAim());
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::Three))
                return Finish(false,TEXT("garden-food"));
            Garden.MealsCooked=1;
            if(!Accounts() || InBag()!=1 || TableStock()!=2)return Finish(false,TEXT("garden-cook-book"));
            const auto* Catalog=UCraftingCatalog::Load();
            const int32 Index=Catalog?Catalog->Recipes.IndexOfByPredicate([](const auto& Recipe){return Recipe.Id==TEXT("PlantingSeeds");}):INDEX_NONE;
            if(Index<0 || !CFInputQA::Press(Hero,EKeys::C) || !Hero->IsBackpackOpen())return Finish(false,TEXT("garden-open"));
            for(int32 I=0;I<Index;++I)if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("garden-choice"));
            if(!CFInputQA::Press(Hero,EKeys::Enter) || !CFInputQA::Press(Hero,EKeys::C) || Hero->IsBackpackOpen())
                return Finish(false,TEXT("garden-seeds"));
            Garden.SeedBatches=1;
            if(!Accounts() || !WaitingForTrip())return Finish(false,TEXT("garden-seed-book"));
            UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_SEEDS PASS reed=4 bag=1 table=2 fiber=0 meal=0 seeds=3 paid=9 walk=%.1f"),HeroTravel);
            Phase=-1;Photo(TEXT("FarmSeeds"),BenchAim());return true;
        }
        return GoGarden(FVector(-215,-60,40),43) || Finish(false,TEXT("garden-table"));
    }

    bool PlantDuringTrip()
    {
        if(Phase==6)return GoGarden(FVector(-930,-215,40),7) || Finish(false,TEXT("garden-west"));
        if(Phase==7 || Phase==8 || Phase==9)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("garden-return"));
            if(!R)return true;
            if(Phase==7)return GoGarden(FVector(-735,-897,40),8) || Finish(false,TEXT("garden-row"));
            if(Phase==8)return Plan(Farm->GetActorLocation()+FVector(-205,0,55),9) || Finish(false,TEXT("garden-stand"));
            Face(FarmAim());
            if(Hero->TraceFacility()!=Farm.Get() || Hero->GetDistanceTo(Farm.Get())>300 ||
                !CFInputQA::Press(Hero,EKeys::X) || !Farm.IsValid() || !Hero->Feedback.Contains(TEXT("农工正在补料")) ||
                InBag()!=1 || !Fetching() || !Accounts())return Finish(false,TEXT("garden-demolish"));
            Phase=10;Photo(TEXT("FarmReserved"),FarmAim());return true;
        }
        if(Phase==10)
        {
            Face(FarmAim());
            if(Hero->TraceFacility()!=Farm.Get() || !CFInputQA::Press(Hero,EKeys::F2) || Farm->Crop->Seeds!=1 ||
                Farm->Crop->bPlanted)return Finish(false,TEXT("garden-store"));
            Garden.Deposited=1;
            if(!Accounts())return Finish(false,TEXT("garden-store-book"));
            Phase=11;Photo(TEXT("FarmWaiting"),FarmAim());return true;
        }
        if(LoadNow()<3 || !Farmer->Cargo->IsReturning())return true;
        if(Farmer->GetDistanceTo(Craft.Get())<=230 || !Brush->CanReach(Farmer.Get(),220) || OutingWalk<700 ||
            !Hero->SaveProgress(TEXT("PatioFarmSeeded")))return Finish(false,TEXT("garden-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_SEEDED PASS guarded=1 deposited=1 carry=3 left=2 xp=53 bagSeeds=2"));
        return Finish(true,TEXT("garden-seeded"));
    }

    static FVector OldPlot(){return FVector(-300,-900,-15);}
    static FVector NewPlot(){return FVector(-700,-1100,-15);}
    bool MoveGarden()
    {
        Face(FarmAim());
        if(!Fetching() || !BoundWorker() || Hero->TraceFacility()!=Farm.Get() || Farm->PersistentId!=FarmId ||
            !Farm->GetActorLocation().Equals(OldPlot(),.1) || !CFInputQA::Press(Hero,EKeys::B) ||
            !CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Building->IsRelocating())
            return Finish(false,TEXT("farm-move-aim"));
        Face(NewPlot()-FVector(0,0,35));
        if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton) || Hero->Building->IsRelocating() ||
            !Farm->GetActorLocation().Equals(NewPlot(),.1) || Farm->PersistentId!=FarmId ||
            Farm->Crop->Seeds!=1 || !Accounts() || !Fetching() || LoadNow()!=3 || !BoundWorker() ||
            !Hero->SaveProgress(TEXT("PatioFarmMoved")))
        {
            UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_MOVE pos=%s feedback=%s"),*Farm->GetActorLocation().ToString(),*Hero->Feedback);
            return Finish(false,TEXT("farm-move"));
        }
        UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_MOVE PASS same=1 kept=1 cargo=3 paid=9 distance=%.1f"),FVector::Dist2D(OldPlot(),NewPlot()));
        return Finish(true,TEXT("garden-moved"));
    }

    bool RestoreGarden(const UFrontierSaveGame& Save,const FCreatureSaveRecord& Worker,const FFacilitySaveRecord& Table)
    {
        const bool AtPantry=Run==ERun::Pantry;
        if((Run==ERun::MovedHarvest || Run==ERun::MoveFarm) && (Farm->PersistentId!=FarmId ||
            !Farm->GetActorLocation().Equals(Run==ERun::MoveFarm?OldPlot():NewPlot(),.1)))
            return Finish(false,TEXT("garden-position"));
        if(Save.FormatVersion!=FrontierCurrentSaveVersion || !LastFarmer.Equals(Worker.Transform.GetLocation(),.1) ||
            !LastH.Equals(Save.PlayerTransform.GetLocation(),.1) || Hero->HasDeliverySelection() || CutCount()!=3 ||
            Worker.Id!=FarmerId || Worker.CargoItems.FindRef(Material)!=LoadNow() || Farm->Crop->bPlanted ||
            Farm->Crop->Seeds!=int32(!AtPantry) || TableStock()!=2 || Hero->GetDistanceTo(Farm.Get())>300 ||
            (AtPantry?(!Fitted || Site->DoorState!=1 || !AssignedFarm() || InBag()!=5 || Table.CraftRevision!=2 ||
                Worker.WorkSiteId!=FarmId || Worker.PickupFarmId.IsValid() || Table.CollectorFarmId.IsValid()):
                (!BoundWorker() || !IsDoorJob() || Supplied()!=9 || Site->ConstructionWork || CarriedNow() || InBag()!=1 ||
                !Fetching() || !Farmer->Cargo->IsReturning() || LoadNow()!=3 || Worker.PickupFarmId!=FarmId ||
                Worker.PickupLimit!=3 || Table.CraftRevision!=6 || Table.CollectorFarmId!=FarmId || Table.CraftCollectorId!=FarmerId)))
            return Finish(false,TEXT("garden-source"));
        At=LastTime;
        UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_GARDEN PASS planted=0 seeds=%d food=%d bag=%d held=%d linked=%d"),
            Farm->Crop->Seeds,Farm->StoredFood,InBag(),LoadNow(),!AtPantry);
        return true;
    }

    bool WorkGarden()
    {
        if(LastTime-At>55 || HeroTravel>20 || CutCount()!=3)return Finish(false,TEXT("garden-time"));
        Face(FarmAim());
        if(Run==ERun::Pantry)
        {
            if(LastTime-At<2)return true;
            if(!AssignedFarm() || !Fitted || !DoorShape(false) || !SealedRoute() || !RoomIntact() || !StockReady() ||
                Hero->TraceFacility()!=Farm.Get() || !CFInputQA::Press(Hero,EKeys::O))
                return Finish(false,TEXT("garden-take"));
            Garden.Collected=1;
            if(!Accounts() || !AtFarm() || !CFInputQA::Press(Hero,EKeys::O) || !Accounts() ||
                !Hero->SaveProgress(TEXT("PatioFarmTaken")))return Finish(false,TEXT("garden-duplicate"));
            UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_TAKEN PASS food=1 seeds=2 farm=0 twice=0 closed=1 table=2 bag=5"));
            return Finish(true,TEXT("garden-taken"));
        }
        if(Phase==-1)
        {
            if(LoadNow())return (LoadNow()==3 && Fetching() && BoundWorker() && Supplied()==9) || Finish(false,TEXT("garden-haul"));
            if(!AssignedFarm() || Farmer->GetDistanceTo(Craft.Get())>221 || Farmer->GetDistanceTo(Farm.Get())<450 ||
                !BoundWorker() || TableStock()+CarriedNow()!=5 || Supplied()!=9)return Finish(false,TEXT("garden-drop"));
            BackStart=OutingWalk;Phase=0;
        }
        if(!AssignedFarm() || (Site->bUnderConstruction && !BoundWorker()))return Finish(false,TEXT("garden-lost"));
        if(Phase==0 && CarriedNow())
        {
            if(CarriedNow()!=3 || Pet->GetDistanceTo(Craft.Get())>221 || TableStock()!=2)return Finish(false,TEXT("garden-load"));
            Phase=1;
        }
        if(Phase==1 && Supplied()==12)
        {
            if(CarriedNow() || Pet->GetDistanceTo(Site.Get())>221)return Finish(false,TEXT("garden-pay"));
            Phase=2;
        }
        if(Farm->Crop->bPlanted)
        {
            const float Work=Farm->Crop->GrowthWork;
            if(Run==ERun::MovedHarvest && FVector::Dist(LastFarmer,OldPlot())<=220)return Finish(false,TEXT("garden-old-plot"));
            if(!FMath::IsFinite(Work) || Work<LastGrowth || Farmer->GetDistanceTo(Farm.Get())>220 || OutingWalk-BackStart<300 ||
                (!SawSprout && Work>1))return Finish(false,TEXT("garden-growth"));
            if(!SawSprout)UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_SPROUT PASS returned=1 seed=0 food=0 xp=53 walk=%.1f"),OutingWalk-BackStart);
            SawSprout=true;LastGrowth=Work;
            if(Work>=2)Photo(TEXT("FarmGrowth"),FarmAim());
        }
        if(!Garden.Harvests || Site->bUnderConstruction)return true;
        if(Phase!=2 || !Fitted || !RoomIntact() || !DoorShape(false) || Site->DoorState!=1 || InBag()!=5 || TableStock()!=2 ||
            Pet->Activity!=ECreatureActivity::Follow || Farmer->Experience!=54 || !StockReady() || Farm->Crop->IsOccupied() ||
            Farm->StoredFood!=1 || Farmer->Cargo->CanBorrowFarmer())return Finish(false,TEXT("garden-end"));
        if(Photo(TEXT("FarmHarvest"),FarmAim()))return true;
        if(Run==ERun::MovedHarvest)
            UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_RELOCATED PASS same=1 old=0 new=1 food=1 oldDistance=%.1f newDistance=%.1f"),
                FVector::Dist(LastFarmer,OldPlot()),Farmer->GetDistanceTo(Farm.Get()));
        if(!Hero->SaveProgress(TEXT("PatioFarmFed")))return Finish(false,TEXT("garden-fed-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_SHIFT_HARVEST PASS food=1 xp=54 seed=0 paid=12 refund=4 table=2 bag=5 linked=0"));
        return Finish(true,TEXT("garden-fed"));
    }
