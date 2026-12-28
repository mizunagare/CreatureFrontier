// 从开放门框开始，给建造者留 9 份，另一名伙伴按门框的实际缺口给原制作台补 3 份。
struct FPatioDuo : FPatioDoorCrew
{
    enum class ERun { Gap, Pick, Done, Cancel, Recall, Share, Full, Fault, Rest, Resume, Stop, Bare, BareDone, Verify,
        Guard, Sow, Harvest, Pantry, MoveFarm, MovedHarvest };
    ERun Run=ERun::Gap;
    bool Borrow=false;
    double OutingWalk=0,BackStart=0;
    bool AssignedFarm()const
    {
        return Farmer->WorkSite==Farm.Get() && Farm->PersistentId==FarmId && Farmer->Activity==ECreatureActivity::Work &&
            !Farmer->bResumeWorkAfterRest && !Farmer->GetFieldResource() && !Farmer->Cargo->HasOrder() &&
            !Farmer->Cargo->ReturnFarm() && !Farmer->Cargo->Count() && !UCompanionCargoComponent::Collector(Craft.Get());
    }
    bool AtFarm()const{return AssignedFarm() && Farmer->Cargo->CanBorrowFarmer();}
    bool AfterTrip()const{return Borrow?AssignedFarm():WithHero();}
    int32 CutCount()const{return 5-Brush->Remaining;}
    int32 LoadNow()const{return Farmer->Cargo->Count();}
    bool Fetching(bool ExpectFieldRest=false)const
    {
        return Farmer->Cargo->IsPickup() && Farmer->Cargo->HasOrder() && Farmer->GetFieldResource()==Brush.Get() &&
            Farmer->Cargo->ReturnFarm()==(Borrow?Farm.Get():nullptr) &&
            Farmer->Cargo->GetDestination()==Craft.Get() && !Farmer->WorkSite && !Farmer->GetCraftReturnPost() &&
            Farmer->Cargo->PickupSite()==NorthRecord.Id && UCompanionCargoComponent::Collector(Craft.Get())==Farmer.Get() &&
            Farmer->Activity==(ExpectFieldRest?ECreatureActivity::Rest:ECreatureActivity::Work) && Farmer->bResumeWorkAfterRest==ExpectFieldRest;
    }
    bool WithHero()const
    {
        return !Farmer->Cargo->HasOrder() && !Farmer->Cargo->IsPickup() && !Farmer->GetFieldResource() && !Farmer->Cargo->ReturnFarm() &&
            !Farmer->Cargo->PickupSite().IsValid() && !Farmer->WorkSite && !UCompanionCargoComponent::Collector(Craft.Get()) &&
            Farmer->Activity==ECreatureActivity::Follow;
    }
    bool RestCollector()
    {
        Face(LastFarmer);
        if(Hero->TraceCreature()!=Farmer.Get() || !CFInputQA::Press(Hero,EKeys::L) || !Hero->IsCommandTarget(Farmer.Get()) ||
            Hero->IsCommandTarget(Pet.Get()) || !CFInputQA::Press(Hero,EKeys::T) || !BoundWorker() ||
            !Fetching(true) || LoadNow()!=3 || !Farmer->Cargo->IsReturning() || !Hero->SaveProgress(TEXT("PatioDuoRest")))
            return Finish(false,TEXT("duo-rest"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_REST PASS held=3 delivery=1 resume=1 builder=1"));
        return Finish(true,TEXT("duo-rest"));
    }
    bool RecallBuilder()
    {
        Face(LastP);
        if(Hero->TraceCreature()!=Pet.Get() || !CFInputQA::Press(Hero,EKeys::L) || Hero->IsCommandTarget(Farmer.Get()) ||
            !Hero->IsCommandTarget(Pet.Get()) || !CFInputQA::Press(Hero,EKeys::F) || Pet->Construction->GetSite() ||
            Pet->Activity!=ECreatureActivity::Follow || Site->ConstructionCrateId.IsValid() || !WithHero() || LoadNow()!=3 ||
            Supplied()!=9 || Site->ConstructionWork || TableStock()!=2 || !Hero->SaveProgress(TEXT("PatioDuoStop")))
            return Finish(false,TEXT("duo-stop-builder"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_STOP PASS builder=0 follow=2 held=3 paid=9 reserve=2"));
        return Finish(true,TEXT("duo-stop"));
    }
    bool InField()const{return Run==ERun::Pick || Run==ERun::Bare || Run==ERun::Guard || Run==ERun::Sow;}
    bool IsHarvest()const{return Run==ERun::Harvest || Run==ERun::MovedHarvest;}
    bool GardenRun()const{return Run==ERun::Sow || IsHarvest() || Run==ERun::Pantry || Run==ERun::MoveFarm;}
    FFieldLedger Garden;
    bool Accounts(){return DoorAccounts(true,NoRecipe(),GardenRun()?&Garden:nullptr);}
    bool NoRecipe()const{return Run==ERun::BareDone || (Run==ERun::Bare && Phase!=-1);}
    bool WaitingForTrip()
    {
        if(!BoundWorker() || Site->ConstructionWork || LoadNow()!=CutCount() || InBag()!=3-2*Garden.MealsCooked)return false;
        if(NoRecipe())
        {
            if(Supplied()+CarriedNow()+TableStock()!=11 || CutCount()>1 ||
                FConstructionSupply::Inspect(Craft.Get()).Demand().Shortfall!=1)return false;
        }
        else if(Supplied()!=9 || TableStock()!=2 || CarriedNow() ||
            FConstructionSupply::Inspect(Craft.Get()).Demand().Shortfall!=3)return false;
        return true;
    }
    bool SaveSingle()
    {
        if(LoadNow()!=1 || !Farmer->Cargo->IsReturning())return true;
        if(Supplied()!=11 || TableStock() || !Hero->SaveProgress(TEXT("PatioDuoOne")))return Finish(false,TEXT("duo-single-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_SINGLE PASS claimed=2 taken=1 left=4 recipe=0"));
        return Finish(true,TEXT("duo-one"));
    }
    bool VerifyDoor()
    {
        if(!Fitted || !RoomIntact() || !AfterTrip() || !StockReady() || Supplied() || InBag()!=7 || CarriedNow() ||
            LoadNow() || CutCount()!=3 || Pet->Activity!=ECreatureActivity::Follow || LastTime-At>12)
            return Finish(false,TEXT("duo-recheck"));
        if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(Phase==-1)
        {
            Face(FVector(0,-200,100));
            if(!SealedRoute() || AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Site->DoorState!=2 || !DoorShape(true))return Finish(false,TEXT("duo-reopen"));
            Phase=0;At=LastTime;return true;
        }
        if(!CheckNorthRoute(true) || !Hero->SaveProgress(TEXT("PatioDuoOpen")))return Finish(false,TEXT("duo-open"));
        if(Borrow && !AtFarm())return Finish(false,TEXT("farm-open"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_VERIFY PASS sealed=1 open=1 follow=%d reserve=2 bag=7 duplicate=0 farm=%d"),Borrow?1:2,Borrow);
        return Finish(true,TEXT("duo-open"));
    }
    bool StartDuo()
    {
        const auto* Args=FCommandLine::Get();
        Borrow=FParse::Param(Args,TEXT("CFFarmRelief"));
        if(FParse::Param(Args,TEXT("CFDuoPick")))Run=ERun::Pick;
        if(FParse::Param(Args,TEXT("CFDuoDone")))Run=ERun::Done;
        if(FParse::Param(Args,TEXT("CFDuoCancel")))Run=ERun::Cancel;
        if(FParse::Param(Args,TEXT("CFDuoRecall")))Run=ERun::Recall;
        if(FParse::Param(Args,TEXT("CFDuoShare")))Run=ERun::Share;
        if(FParse::Param(Args,TEXT("CFDuoFull")))Run=ERun::Full;
        if(FParse::Param(Args,TEXT("CFDuoFault")))Run=ERun::Fault;
        if(FParse::Param(Args,TEXT("CFDuoRest")))Run=ERun::Rest;
        if(FParse::Param(Args,TEXT("CFDuoResume")))Run=ERun::Resume;
        if(FParse::Param(Args,TEXT("CFDuoStop")))Run=ERun::Stop;
        if(FParse::Param(Args,TEXT("CFDuoBare")))Run=ERun::Bare;
        if(FParse::Param(Args,TEXT("CFDuoBareDone")))Run=ERun::BareDone;
        if(FParse::Param(Args,TEXT("CFDuoVerify")))Run=ERun::Verify;
        if(FParse::Param(Args,TEXT("CFDuoGuard")))Run=ERun::Guard;
        if(FParse::Param(Args,TEXT("CFDuoSow")))Run=ERun::Sow;
        if(FParse::Param(Args,TEXT("CFDuoHarvest")))Run=ERun::Harvest;
        if(FParse::Param(Args,TEXT("CFDuoPantry")))Run=ERun::Pantry;
        if(FParse::Param(Args,TEXT("CFDuoMove")))Run=ERun::MoveFarm;
        if(FParse::Param(Args,TEXT("CFDuoMoved")))Run=ERun::MovedHarvest;
        if(!Borrow && (GardenRun() || Run==ERun::Guard))return Finish(false,TEXT("farm-mode"));
        if(GardenRun() && Run!=ERun::Sow)Garden={1,1,1,1,Run==ERun::Pantry?1:0,0};
        if(Run==ERun::Gap)return StartCrew();
        Moved=true;
        if(!BindRoom())return false;
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;}):nullptr;
        const auto* Table=Source?Source->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;}):nullptr;
        const bool LoadedSource=!InField();
        const int32 Reserve=NoRecipe()?0:2;
        const auto* Mason=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        if(!Worker || !Table || !Mason || !LastP.Equals(Mason->Transform.GetLocation(),.1) ||
            !FMath::IsNearlyEqual(Mason->Stamina,Pet->Stamina) || !FMath::IsNearlyEqual(Worker->Stamina,Farmer->Stamina) ||
            !FMath::IsNearlyEqual(Mason->Nutrition,Pet->Nutrition) || !FMath::IsNearlyEqual(Worker->Nutrition,Farmer->Nutrition) ||
            !Accounts())return Finish(false,TEXT("duo-actors"));
        if(GardenRun() && Run!=ERun::Sow)return RestoreGarden(*Source,*Worker,*Table);
        if(Run==ERun::Verify)
        {
            At=LastTime;
            return (Fitted && Site->DoorState==1 && AfterTrip() && !Hero->HasDeliverySelection() &&
                !Worker->PickupFarmId.IsValid() && !Table->CollectorFarmId.IsValid() &&
                (!Borrow || (Source->FormatVersion==FrontierCurrentSaveVersion && Worker->WorkSiteId==FarmId && LastFarmer.Equals(Worker->Transform.GetLocation(),.1))) &&
                !Worker->PickupLimit && !Worker->PickupSiteId.IsValid() && Table->CraftRevision==2 &&
                !Mason->ConstructionModuleId.IsValid()) || Finish(false,TEXT("duo-end-source"));
        }
        if(Source->FormatVersion<42 || Hero->HasDeliverySelection() ||
            !LastFarmer.Equals(Worker->Transform.GetLocation(),.1) || !LastH.Equals(Source->PlayerTransform.GetLocation(),.1) ||
            !BoundWorker() || !IsDoorJob() || Site->ConstructionWork!=0 ||
            Supplied()!=11-Reserve || CarriedNow() || TableStock()!=Reserve || InBag()!=3 || CutCount()!=(LoadedSource?1+Reserve:0) ||
            LoadNow()!=CutCount() || Table->CraftRevision!=(LoadedSource?(Borrow?6:5):2) || Worker->PickupLimit!=LoadNow() ||
            (Borrow && LoadedSource && Source->FormatVersion!=FrontierCurrentSaveVersion) ||
            Worker->PickupFarmId!=(Borrow && LoadedSource?FarmId:FGuid()) || Table->CollectorFarmId!=Worker->PickupFarmId ||
            (LoadedSource && (!Fetching(Run==ERun::Resume) || !Farmer->Cargo->IsReturning() || Worker->PickupSiteId!=NorthRecord.Id || Table->CraftCollectorId!=FarmerId)) ||
            (!LoadedSource && (Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work)))
            return Finish(false,TEXT("duo-source"));
        LastDelivery=Supplied();At=LastTime;
        if(Borrow)UE_LOG(LogTemp,Display,TEXT("CF_FARM_SHIFT_SOURCE PASS assigned=%d linked=%d revision=%d"),!LoadedSource,LoadedSource,Table->CraftRevision);
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_SOURCE PASS version=%d builder=1 collected=%d load=%d bench=%d delivered=%d bag=3"),Source->FormatVersion,CutCount(),LoadNow(),TableStock(),Supplied());
        return true;
    }
    bool MakeGap()
    {
        if(Phase<6)return OrderDoor(true);
        const auto Need=FConstructionSupply::Inspect(Craft.Get()).Demand();
        if(!TransferBatch(3) || LastTime-At>45 || OldProgress || Need.Shortfall!=3 ||
            Need.SingleSite!=NorthRecord.Id || Need.Transit!=CarriedNow())return Finish(false,TEXT("duo-haul"));
        if(Supplied()!=9)return true;
        if(Phase==6)
        {
            if(TableStock()!=2 || Loads!=3 || !CheckNorthRoute(true))return Finish(false,TEXT("duo-gap-count"));
            Phase=7;At=LastTime;StandStamina=Pet->Stamina;Photo(TEXT("DuoGap"),BenchAim());return true;
        }
        if(LastTime-At<2)return true;
        if(Pet->Stamina<StandStamina)return Finish(false,TEXT("duo-idle"));
        Face(FVector(0,-200,245));
        if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !Site->ConstructionStatus(Hero).Contains(TEXT("对材料点Shift+E")) ||
            !Hero->GetDeliverySelectionStatus().Contains(TEXT("工地缺3")))return Finish(false,TEXT("duo-instructions"));
        if(Photo(TEXT("DuoDoor"),FVector(0,-200,245)))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_GAP PASS trips=3 reserve=2 need=3 transit=0 idle=1"));
        Face(BenchAim());
        return SaveCrew(TEXT("PatioDuoGap"),TEXT("duo-gap"));
    }

    bool StartCollection()
    {
        if(!WaitingForTrip())return Finish(false,TEXT("duo-waiting"));
        if(Phase==-1)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Run==ERun::Sow && !Garden.SeedBatches)
                return GoGarden(Reed->GetActorLocation()+FVector(150,-160,40),40) || Finish(false,TEXT("garden-reed-route"));
            Face(BenchAim());
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) || Hero->GetDeliveryWorkshop()!=Craft.Get())
                return Finish(false,TEXT("duo-v"));
            if(Run==ERun::Bare && (!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::ShiftPress(Hero,EKeys::Enter) ||
                !Craft->CraftRecipeId.IsNone() || !CFInputQA::Press(Hero,EKeys::C) || Hero->IsBackpackOpen() ||
                !DoorAccounts(true,true) || FConstructionSupply::Inspect(Craft.Get()).Demand().Shortfall!=1))
                return Finish(false,TEXT("duo-release-reserve"));
            return Plan(FVector(-705,-20,40),0) || Finish(false,TEXT("duo-around"));
        }
        if(Phase<5)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("duo-walk"));}
            if(!R)return true;
            if(Phase==0)return Plan(FVector(-604,-692,40),1) || Finish(false,TEXT("duo-field"));
            if(Phase==1)
            {
                Face(LastFarmer);
                if(Borrow && Run==ERun::Pick && Photo(TEXT("FarmReady"),LastFarmer))return true;
                if(Hero->TraceCreature()!=Farmer.Get() || !CFInputQA::Press(Hero,EKeys::L) ||
                    !Hero->IsCommandTarget(Farmer.Get()) || Hero->IsCommandTarget(Pet.Get()) ||
                    !BoundWorker())return Finish(false,TEXT("duo-select"));
                if(Borrow)
                {
                    if(!AtFarm())return Finish(false,TEXT("farm-wait"));
                    UE_LOG(LogTemp,Display,TEXT("CF_FARM_SHIFT_SELECT PASS empty=1 at_post=1 recalled=0"));
                }
                else if(!CFInputQA::Press(Hero,EKeys::F) || !WithHero())return Finish(false,TEXT("duo-recall"));
                return Plan(FVector(-704,-400,40),2) || Finish(false,TEXT("duo-west"));
            }
            if(Phase==2)return Plan(FVector(-710,40,40),3) || Finish(false,TEXT("duo-river"));
            if(Phase==3)return Plan(Brush->GetActorLocation()+FVector(-185,150,40),4) || Finish(false,TEXT("duo-brush"));
            Phase=5;At=LastTime;
        }
        if(Phase==5)
        {
            Face(Brush->GetActorLocation());
            if(Hero->TraceResource()!=Brush.Get())return LastTime-At<5 || Finish(false,TEXT("duo-aim"));
            if(Photo(TEXT("DuoHint"),Brush->GetActorLocation()))return true;
            if(Run==ERun::Guard)return GuardFarm();
            if(Hero->GetDeliveryWorkshop()!=Craft.Get() || !Hero->IsCommandTarget(Farmer.Get()) || !(Borrow?AtFarm():WithHero()) ||
                !CFInputQA::ShiftPress(Hero,EKeys::E) || !Fetching() ||
                !Hero->Feedback.Contains(NoRecipe()?TEXT("最多1份材料"):TEXT("最多3份材料")) ||
                !Hero->Feedback.Contains(Borrow?TEXT("借调农工"):TEXT("工地补料")))
                return Finish(false,TEXT("duo-order"));
            if(Borrow && (!Hero->Feedback.Contains(TEXT("交清回原圃")) || Farmer->GetDistanceTo(Brush.Get())<700 ||
                !Farmer->Cargo->Status().Contains(TEXT("补料后回圃"))))return Finish(false,TEXT("farm-order"));
            UE_LOG(LogTemp,Display,TEXT("CF_DUO_ORDER PASS selected=1 bench=1 limit=%d door=1 keep=%d"),NoRecipe()?1:3,NoRecipe()?0:2);
            Phase=6;At=LastTime;Photo(TEXT("DuoOrder"),Brush->GetActorLocation());
            return true;
        }
        if(!Fetching() || LastTime-At>35)return Finish(false,TEXT("duo-pick"));
        if(NoRecipe())return SaveSingle();
        if(Run==ERun::Sow)return PlantDuringTrip();
        if(Phase==6)return Plan(FVector(-215,-60,40),7) || Finish(false,TEXT("duo-look-back"));
        if(Phase==7)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("duo-back"));}
            if(!R)return true;
            Phase=8;
        }
        Face(BenchAim());
        if(LoadNow()<3 && Hero->TraceFacility()==Craft.Get() && Photo(TEXT("DuoTransit"),BenchAim()))return true;
        if(LoadNow()!=3 || !Farmer->Cargo->IsReturning())return true;
        if(Borrow && (OutingWalk<700 || !Brush->CanReach(Farmer.Get(),220)))return Finish(false,TEXT("farm-harvest"));
        if(Borrow)UE_LOG(LogTemp,Display,TEXT("CF_FARM_SHIFT_PICK PASS out=1 linked=1 walk=%.1f"),OutingWalk);
        if(Farmer->GetDistanceTo(Craft.Get())<=230 || Hero->TraceFacility()!=Craft.Get() || !Hero->SaveProgress(TEXT("PatioDuoHaul")))
            return Finish(false,TEXT("duo-load-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_PICK PASS qty=3 left=2 held=3 xp=53 dist=%.1f"),Farmer->GetDistanceTo(Craft.Get()));
        return Finish(true,TEXT("duo-haul"));
    }
    bool HaltDuo()
    {
        const bool Cancel=Run==ERun::Cancel;
        if(Phase==-1)
        {
            if(Cancel)
            {
                const FVector Aim(-150,-200,204);
                Face(Aim);
                if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::X) ||
                    !Hero->Feedback.Contains(TEXT("仍携带3份")) || !Hero->Feedback.Contains(TEXT("恢复门框")) ||
                    !RoomIntact() || !Opened() || Pet->Activity!=ECreatureActivity::Follow || Pet->Construction->GetSite() ||
                    !WithHero() || LoadNow()!=3 || InBag()!=12)return Finish(false,TEXT("duo-cancel"));
                UE_LOG(LogTemp,Display,TEXT("CF_DUO_CANCEL PASS restored=1 paid=8 refunded=9 held=3 stopped=2"));
                Phase=0;Photo(TEXT("DuoCancel"),Aim);return true;
            }
            if(Run==ERun::Recall)
            {
                Face(LastFarmer);
                if(Hero->TraceCreature()!=Farmer.Get() || !CFInputQA::Press(Hero,EKeys::L) ||
                    !Hero->IsCommandTarget(Farmer.Get()) || Hero->IsCommandTarget(Pet.Get()) ||
                    !CFInputQA::Press(Hero,EKeys::F) || !WithHero() || LoadNow()!=3 || InBag()!=3 || !BoundWorker())
                    return Finish(false,TEXT("duo-recall-loaded"));
                UE_LOG(LogTemp,Display,TEXT("CF_DUO_RECALL PASS selected=1 stopped=1 kept=3 builder=1"));
            }
            Phase=0;
        }
        if(CutCount()!=3 || TableStock()!=2 || CarriedNow() || LastTime-At>15 || (Cancel?
            !RoomIntact() || !Opened():!BoundWorker() || Supplied()!=9 || Site->ConstructionWork))
            return Finish(false,TEXT("duo-stop"));
        if(Phase==0)
        {
            if(Cancel && (LastTime-At<1.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World)))return true;
            Face(LastFarmer);
            if(Hero->TraceCreature()!=Farmer.Get())return true;
            if((Cancel && !CheckNorthRoute(true)) || !CFInputQA::Press(Hero,EKeys::Z) || !WithHero() || LoadNow() ||
                !DoorAccounts(true) || InBag()!=(Cancel?15:6))return Finish(false,TEXT("duo-return"));
            Phase=1;At=LastTime;
            if(Cancel)Photo(TEXT("DuoTaken"),LastFarmer);
            return true;
        }
        Face(LastFarmer);
        if(Hero->TraceCreature()!=Farmer.Get())return true;
        if(!CFInputQA::Press(Hero,EKeys::Z) || !WithHero() || InBag()!=(Cancel?15:6) || LoadNow() ||
            !Hero->SaveProgress(Cancel?TEXT("PatioDuoOff"):TEXT("PatioDuoBack")))return Finish(false,TEXT("duo-duplicate"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_RECOVER PASS twice=0 xp=53 stock=2 bag=%d"),InBag());
        return Finish(true,Cancel?TEXT("duo-off"):TEXT("duo-back"));
    }

    bool SplitDuo()
    {
        const int32 Extra=Run==ERun::Full?3:1;
        if(Phase==-1)
        {
            Face(BenchAim());
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) || Hero->GetConstructionSupply()!=Craft.Get())
                return Finish(false,TEXT("duo-reselect"));
            Face(FVector(-150,-200,204));
            if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                !Hero->Feedback.Contains(TEXT("已派工")) || !Fetching() || !BoundWorker())return Finish(false,TEXT("duo-repeat"));
            Face(BenchAim());
            if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
                Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Storage->GetSelection()!=int32(Material) ||
                !CFInputQA::Press(Hero,Extra==3?EKeys::Right:EKeys::Enter) || !CFInputQA::Press(Hero,EKeys::E) ||
                InBag()!=3-Extra || TableStock()!=2+Extra || FConstructionSupply::Inspect(Craft.Get()).Demand().Shortfall!=3-Extra)
                return Finish(false,TEXT("duo-deposit"));
            UE_LOG(LogTemp,Display,TEXT("CF_DUO_PREFILL PASS repeated=1 keep=2 added=%d need=%d"),Extra,3-Extra);
            Phase=0;return true;
        }
        if(CutCount()!=3 || LastTime-At>35 || (Site->bUnderConstruction && !BoundWorker()))return Finish(false,TEXT("duo-late"));
        if(Phase==0)
        {
            if(Fetching())
            {
                if(LoadNow()!=3 || FConstructionSupply::Inspect(Craft.Get()).Demand().Shortfall!=3-Extra)
                    return Finish(false,TEXT("duo-remaining"));
                return true;
            }
            if(!WithHero() || LoadNow()!=Extra || InBag()!=3-Extra ||
                (Extra==1 && Farmer->GetDistanceTo(Craft.Get())>221))return Finish(false,TEXT("duo-surplus"));
            UE_LOG(LogTemp,Display,TEXT("CF_DUO_SURPLUS PASS moved=%d held=%d follow=1"),3-Extra,Extra);
            Phase=1;Photo(TEXT("DuoExtra"),BenchAim());return true;
        }
        if(Phase==1)
        {
            Face(LastFarmer);
            if(Hero->TraceCreature()!=Farmer.Get())return true;
            if(!CFInputQA::Press(Hero,EKeys::Z) || !WithHero() || LoadNow() || InBag()!=(Fitted?7:3))
                return Finish(false,TEXT("duo-spare"));
            Phase=2;
        }
        if(Site->bUnderConstruction)return true;
        if(!Fitted || !WithHero() || LoadNow() || InBag()!=7 || TableStock()!=2 || Site->DoorState!=1 ||
            !Hero->SaveProgress(Extra==3?TEXT("PatioDuoFull"):TEXT("PatioDuoSplit")))return Finish(false,TEXT("duo-shared"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_SHARED PASS door=1 stock=2 bag=7 held=0"));
        return Finish(true,TEXT("duo-shared"));
    }

    bool RejectBadDuo()
    {
        const auto* Good=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        TArray<uint8> Before;
        if(!Good || !Hero->SaveProgress(TEXT("DuoGood")) || !UGameplayStatics::LoadDataFromSlot(Before,TEXT("DuoGood"),0))
            return Finish(false,TEXT("duo-good"));
        const int32 LoadCases=Borrow?28:20;
        const int32 WriteCases=Borrow?6:4;
        for(int32 I=0;I<LoadCases;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Good,GetTransientPackage());
            auto* Bench=Bad->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;});
            auto* Door=Bad->HomeModules.FindByPredicate([this](const auto& R){return R.Id==NorthRecord.Id;});
            auto* Mason=Bad->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;});
            auto* Picker=Bad->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;});
            if(!Bench || !Door || !Mason || !Picker)return Finish(false,TEXT("duo-fixture"));
            switch(I)
            {
                case 0: Bad->FormatVersion=41;break;
                case 1: Picker->PickupSiteId.Invalidate();break;
                case 2: Picker->PickupSiteId=West->PersistentId;break;
                case 3: Picker->PickupSiteId=FarmId;break;
                case 4: Picker->PickupLimit=2;break;
                case 5: Picker->PickupLimit=4;break;
                case 6: Picker->PickupRecipe=NAME_None;break;
                case 7: Picker->CargoItems={{Fiber,3}};break;
                case 8: Picker->FieldResourceId=Reed->PersistentId;break;
                case 9: Mason->ConstructionModuleId.Invalidate();break;
                case 10: Door->ConstructionCrateId=CrateId;Door->ConstructionSourceKind=FConstructionSupply::CrateKind;break;
                case 11: Bench->CraftRevision=4;break;
                case 12: Bench->CraftRevision=2;Bench->CraftCollectorId.Invalidate();break;
                case 13: Bench->CraftCollectorId=PetId;break;
                case 14: Bench->bCraftUsesLocalStock=false;break;
                case 15: Picker->ConstructionModuleId=NorthRecord.Id;break;
                case 16: Picker->DeliveryWorkshopId=FarmId;break;
                case 17: Picker->WorkSiteId=FarmId;break;
                case 18: Picker->bResumeWorkAfterRest=true;break;
                case 19: Picker->CargoItems.Reset();Picker->bReturningCargo=true;break;
                case 20: Bad->FormatVersion=42;break;
                case 21: Picker->PickupFarmId.Invalidate();break;
                case 22: Bench->CollectorFarmId.Invalidate();break;
                case 23: Bench->CraftRevision=5;Bench->CollectorFarmId.Invalidate();break;
                case 24: Picker->PickupFarmId=TroughId;break;
                case 25: Picker->PickupFarmId=Bench->CollectorFarmId=PostId;break;
                case 26: Mason->PickupFarmId=FarmId;break;
                case 27: Picker->PickupFarmId=Bench->CollectorFarmId=NorthRecord.Id;break;
            }
            TArray<uint8> After;
            if(!UGameplayStatics::SaveGameToSlot(Bad,TEXT("DuoBad"),0) || Hero->LoadProgress(TEXT("DuoBad")) ||
                !Pet.IsValid() || !Craft.IsValid() || !Farmer.IsValid() || !DoorAccounts(true) || !BoundWorker() || !Fetching() ||
                !Hero->SaveProgress(TEXT("DuoCheck")) || !UGameplayStatics::LoadDataFromSlot(After,TEXT("DuoCheck"),0) || Before!=After)
            {
                UE_LOG(LogTemp,Error,TEXT("CF_DUO_BAD index=%d"),I);
                return Finish(false,TEXT("duo-bad-load"));
            }
        }
        for(int32 I=0;I<WriteCases;++I)
        {
            const FName OriginalRecipe=Craft->CraftRecipeId;
            if(I==0)Farmer->CarriedSeeds=1;
            if(I==1)Site->ConstructionCrateId=FarmId;
            if(I==2)Farmer->WorkSite=Farm.Get();
            if(I==3)Craft->CraftRecipeId=TEXT("PlantingSeeds");
            if(I==4)Farm->RequiredSpecialty=EWorkSpecialty::Feeding;
            if(I==5)Farm->PersistentId=PostId;
            const bool Rejected=!Hero->SaveProgress(TEXT("DuoGood")) && Hero->Feedback.Contains(TEXT("原存档未覆盖"));
            Farm->RequiredSpecialty=EWorkSpecialty::Farming;Farm->PersistentId=FarmId;
            Farmer->CarriedSeeds=0;Farmer->WorkSite=nullptr;Site->ConstructionCrateId=CraftId;Craft->CraftRecipeId=OriginalRecipe;
            TArray<uint8> After;
            if(!Rejected || !UGameplayStatics::LoadDataFromSlot(After,TEXT("DuoGood"),0) || Before!=After || !Fetching() ||
                !DoorAccounts(true) || !BoundWorker())return Finish(false,TEXT("duo-bad-write"));
        }
        if(!Hero->SaveProgress(TEXT("PatioDuoSafe")))return Finish(false,TEXT("duo-safe"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_SAFE PASS read=%d write=%d unchanged=1"),LoadCases,WriteCases);
        return Finish(true,TEXT("duo-safe"));
    }

    bool FinishDuo()
    {
        const int32 ReservedCount=NoRecipe()?0:2;
        const int32 Quantity=1+ReservedCount;
        if(LastTime-At>55 || CutCount()!=Quantity)return Finish(false,TEXT("duo-time"));
        if(Phase==-1)
        {
            if(LoadNow()==Quantity)return Fetching() || (Run==ERun::Resume && Fetching(true)) || Finish(false,TEXT("duo-route"));
            if(!AfterTrip() || LoadNow() || TableStock()+CarriedNow()!=ReservedCount+Quantity || Supplied()!=12-Quantity || Farmer->GetDistanceTo(Craft.Get())>221)
                return Finish(false,TEXT("duo-drop"));
            if(Borrow && Farmer->GetDistanceTo(Farm.Get())<450)return Finish(false,TEXT("farm-drop"));
            BackStart=OutingWalk;
            UE_LOG(LogTemp,Display,TEXT("CF_DUO_DROP PASS qty=%d follow=%d dist=%.1f"),Quantity,!Borrow,Farmer->GetDistanceTo(Craft.Get()));
            Phase=0;
            if(Borrow)Photo(TEXT("FarmDrop"),BenchAim());
        }
        if(!AfterTrip() || LoadNow())return Finish(false,TEXT("duo-extra"));
        if(Phase==0 && CarriedNow())
        {
            if(CarriedNow()!=Quantity || TableStock()!=ReservedCount || Pet->GetDistanceTo(Craft.Get())>221)return Finish(false,TEXT("duo-take"));
            Phase=1;
        }
        if(Phase==1 && Supplied()==12)
        {
            if(CarriedNow() || Pet->GetDistanceTo(Site.Get())>221)return Finish(false,TEXT("duo-pay"));
            Phase=2;Photo(TEXT("DuoPaid"),FVector(0,-200,245));return true;
        }
        if(Site->bUnderConstruction)return BoundWorker() || Finish(false,TEXT("duo-lost"));
        if(Phase!=2 || !Fitted || Site->DoorState!=1 || InBag()!=7 || TableStock()!=ReservedCount || Pet->Activity!=ECreatureActivity::Follow ||
            !DoorShape(false) || !Site->ClearsCompletedPawn(Pet.Get(),LastP) || !Site->ClearsCompletedPawn(Farmer.Get(),LastFarmer) ||
            !Site->ClearsCompletedPawn(Hero,LastH))return Finish(false,TEXT("duo-done"));
        Face(FVector(0,-200,100));
        if(Photo(TEXT("DuoDone"),FVector(0,-200,100)))return true;
        if(Borrow)
        {
            if(!AtFarm())return true;
            if(OutingWalk-BackStart<300 || Farmer->Cargo->PickupSite().IsValid())return Finish(false,TEXT("farm-travel"));
            UE_LOG(LogTemp,Display,TEXT("CF_FARM_SHIFT_BACK PASS at_post=1 held=0 ready=1 walk=%.1f distance=%.1f"),
                OutingWalk-BackStart,Farmer->GetDistanceTo(Farm.Get()));
        }
        if(!Hero->SaveProgress(NoRecipe()?TEXT("PatioDuoBareDone"):Run==ERun::Resume?TEXT("PatioDuoWake"):TEXT("PatioDuoDone")))return Finish(false,TEXT("duo-done-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_DUO_DONE PASS door=1 supplied=12 reserve=%d refund=4 bag=7 follow=%d farm=%d"),ReservedCount,Borrow?1:2,Borrow);
        return Finish(true,TEXT("duo-done"));
    }

    bool TickDuo()
    {
        const FVector PreviousFarmer=LastFarmer;
        if(!CheckMovement(Run==ERun::Gap || (InField() && Phase<=(Borrow?5:1))))return false;
        OutingWalk+=FVector::Dist2D(PreviousFarmer,LastFarmer);
        if(LastTime>=NextLog)
        {
            NextLog=LastTime+1;
            UE_LOG(LogTemp,Display,TEXT("CF_DUO_TRACE phase=%d hero=%s builder=%s farmer=%s node=%s bench=%d held=%d paid=%d load=%d xp=%d work=%.2f"),
                Phase,*LastH.ToString(),*LastP.ToString(),*LastFarmer.ToString(),*Brush->GetActorLocation().ToString(),
                TableStock(),CarriedNow(),Supplied(),LoadNow(),Farmer->Experience,Site->ConstructionWork);
        }
        if(IsHarvest() && !Garden.Harvests && Farm->StoredFood==1)
        {
            if(!SawSprout || !AssignedFarm() || LastGrowth<5.5f || Farmer->GetDistanceTo(Farm.Get())>220)
                return Finish(false,TEXT("garden-reap"));
            Garden.Harvests=1;
        }
        if(!Accounts())return Finish(false,TEXT("duo-ledger"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Run==ERun::Sow && Phase>=40)return MakeFarmSeed();
        if(Run==ERun::MoveFarm)return MoveGarden();
        if(IsHarvest() || Run==ERun::Pantry)return WorkGarden();
        if(Run==ERun::Gap)return MakeGap();
        if(InField())return StartCollection();
        if(Run==ERun::Verify)return VerifyDoor();
        if(Run==ERun::Stop)return RecallBuilder();
        if(Run==ERun::Rest)return RestCollector();
        if(Run==ERun::Cancel || Run==ERun::Recall)return HaltDuo();
        if(Run==ERun::Share || Run==ERun::Full)return SplitDuo();
        if(Run==ERun::Fault)return RejectBadDuo();
        return FinishDuo();
    }

    // 旧线路仍按原规则核账。额外分支从同一缺料档准备种子，实际入圃、复工和收粮。
    #include "PatioFarmShift.inl"
};
