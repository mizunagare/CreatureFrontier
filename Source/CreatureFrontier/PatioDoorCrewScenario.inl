// 从第 23 段的开放门框分出伙伴装门路线。只通过正常按键存料、确认、派工、撤单、让路。
// 旧框实付 8 仅在装好后退 4；制作台中做饭的 2 份在全部施工阶段都不能被拿走。
struct FPatioDoorCrew : FPatioLatch
{
    enum class EStep { Carry, Undo, Wait, FinishDoor, Open, Fault, WestOnly };
    EStep Step=EStep::Carry;
    int32 TableStock()const{return Craft->CraftInventory->Count(Material);}
    int32 Supplied()const{return Site->StorageInventory->Count(Material);}
    int32 InBag()const{return Hero->Inventory->Count(Material);}
    int32 CarriedNow()const{return Pet->CargoInventory->Count(Material);}
    bool IsDoorJob()const{return Site->bUnderConstruction && Site->GetKind()==EHomeModuleKind::Door;}
    bool BoundWorker()const
    {
        return Pet->Construction->GetSite()==Site.Get() && !Pet->WorkSite && !Pet->bResumeWorkAfterRest &&
            Pet->Activity==ECreatureActivity::Work && Site->ConstructionCrateId==CraftId &&
            Site->ConstructionSourceKind==FConstructionSupply::WorkshopKind;
    }

    // 只有实采、做饭、制种与补种按键已经通过时才推进本分支账本。旧路线全部为零。
    struct FFieldLedger
    {
        int32 FiberTaken=0,MealsCooked=0,SeedBatches=0,Deposited=0,Harvests=0,Collected=0;
    };
    bool DoorAccounts(bool Duo=false,bool NoOrder=false,const FFieldLedger* Garden=nullptr)
    {
        const FFieldLedger Empty;
        const auto& Field=Garden?*Garden:Empty;
        if(!Site.IsValid() || !West.IsValid() || West->DoorState!=(Step==EStep::WestOnly && Phase>=0?2:1) || !Trough.IsValid() || !Post.IsValid() ||
            !Supply.IsValid() || !Reed.IsValid() || !CheckPatio() || Crate->StorageInventory->Count(Material) ||
            Farmer->CarriedFood || Farmer->CarriedSeeds || Farmer->Cargo->Count()!=Farmer->CargoInventory->Count(Material) ||
            Pet->CarriedFood || Pet->CarriedSeeds || Pet->GetFieldResource() || Pet->HasMealRun() ||
            Pet->Cargo->HasOrder() || Pet->Cargo->Count()!=CarriedNow() || Pet->GetCraftReturnPost() ||
            Trough->PersistentId!=TroughId || Trough->StoredFood || Post->PersistentId!=PostId || Farm->StoredFood!=Field.Harvests-Field.Collected ||
            Reed->Remaining!=5-Field.FiberTaken || Supply->Remaining!=4 || !Craft->GetActorTransform().Equals(SideBench(),.1) ||
            Hero->Inventory->Count(Food)!=Field.MealsCooked-Field.SeedBatches+Field.Collected ||
            Hero->Inventory->Count(Fiber)!=Field.FiberTaken-Field.SeedBatches ||
            Hero->Inventory->Count(Seeds)!=3*Field.SeedBatches-Field.Deposited ||
            (Garden && Farm->Crop->Seeds+int32(Farm->Crop->bPlanted)+Field.Harvests!=Field.Deposited) ||
            Craft->CraftInventory->Count(Fiber) || Craft->CraftInventory->Count(Seeds))return false;

        const int32 Harvested=5-Brush->Remaining;
        if(Harvested<0 || Harvested>(Duo?3:0) || Farmer->Experience!=50+Harvested+Field.Harvests || Farmer->Cargo->Count()>Harvested)return false;
        const bool ClosedJob=!Site->bUnderConstruction && Site->GetKind()==EHomeModuleKind::Door;
        const int32 Meals=Craft->CraftInventory->Count(Food);
        if(NoOrder)
        {
            const auto Bench=FConstructionSupply::Inspect(Craft.Get());
            if(!Duo || Meals || !Craft->CraftRecipeId.IsNone() || Craft->bCraftUsesLocalStock || Craft->CraftWork ||
                Bench.Reserved || Bench.Available()!=TableStock())return false;
        }
        else if(Meals==0)
        {
            const auto* Recipe=Craft->ReadyCraftRecipe(Hero);
            const auto Bench=FConstructionSupply::Inspect(Craft.Get());
            if(!Recipe || Recipe->Output!=Food || Recipe->OutputAmount!=1 || Recipe->Inputs.FindRef(Material)!=2 ||
                !Craft->bCraftUsesLocalStock || TableStock()<2 || Bench.Reserved!=2 || Bench.Available()!=TableStock()-2 ||
                (Step!=EStep::Open && Craft->CraftWork!=0))return false;
        }
        else if(Meals!=1 || Step!=EStep::Open || !FinalMeal())return false;
        if(Pet->Experience!=34+Meals || InBag()+TableStock()+CarriedNow()+Supplied()+2*Meals+
            Site->PaidMaterials+(ClosedJob?4:0)+Farmer->Cargo->Count()+2*Field.MealsCooked!=22+Harvested)return false;
        if(!Site->bUnderConstruction)
        {
            Fitted=ClosedJob;
            return !Pet->Construction->GetSite() && RoomIntact();
        }
        if(!IsDoorJob() || Site->DoorState!=1 || Site->PersistentId!=NorthRecord.Id || Site->FloorId!=NorthRecord.FloorId ||
            !Site->GetActorTransform().Equals(NorthRecord.Transform,.01) || !Site->ConstructionOriginalDefinition ||
            Site->ConstructionOriginalDefinition->Kind!=EHomeModuleKind::Doorway || Site->PaidMaterials!=8 ||
            Site->Definition->MaterialCost!=12 || !DoorShape(true) || (Pet->Construction->GetSite() && !BoundWorker()))return false;
        auto Layout=HomeLayout::Collect(World);
        FString Why;
        return HomeLayout::Validate(Layout,Why) && Layout.RemoveAll([this](const auto& R){return R.Id==NorthRecord.Id;})==1 &&
            HouseMatches(Layout,0);
    }

    bool StartCrew()
    {
        const auto* Args=FCommandLine::Get();
        if(FParse::Param(Args,TEXT("CFCrewUndo")))Step=EStep::Undo;
        if(FParse::Param(Args,TEXT("CFCrewWait")))Step=EStep::Wait;
        if(FParse::Param(Args,TEXT("CFCrewFinish")))Step=EStep::FinishDoor;
        if(FParse::Param(Args,TEXT("CFCrewOpen")))Step=EStep::Open;
        if(FParse::Param(Args,TEXT("CFCrewFault")))Step=EStep::Fault;
        if(FParse::Param(Args,TEXT("CFCrewWest")))Step=EStep::WestOnly;
        Moved=true;
        if(!BindRoom())return false;
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Table=Source?Source->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;}):nullptr;
        const bool Start=Step==EStep::Carry,End=Step==EStep::Open || Step==EStep::WestOnly,Waiting=Step==EStep::FinishDoor;
        const bool Active=!Start && !End;
        if(!Worker || !Table || Hero->HasDeliverySelection() || !DoorAccounts() || Craft->CraftWork || Pet->Experience!=34 ||
            !Table->CraftStock.OrderIndependentCompareEqual(Craft->CraftInventory->GetStacks()) || Table->CraftRecipe!=Craft->CraftRecipeId ||
            !Worker->Transform.GetLocation().Equals(LastP,.1) || !Source->PlayerTransform.GetLocation().Equals(LastH,.1) ||
            !FMath::IsNearlyEqual(Worker->Stamina,Pet->Stamina) || !FMath::IsNearlyEqual(Worker->Nutrition,Pet->Nutrition) ||
            Site->DoorState!=(Start?0:1) || (Start && (!Opened() || !WaitInside())) || (End && (!Fitted || Pet->Activity!=ECreatureActivity::Follow)) ||
            Active!=IsDoorJob() || (Active && (!BoundWorker() || Source->FormatVersion<41)) ||
            Worker->ConstructionModuleId!=(Active?NorthRecord.Id:FGuid()) || InBag()!=(Start?12:End?4:0) ||
            Site->ConstructionWork!=(Waiting?6:0) || Site->ConstructionWork!=NorthRecord.ConstructionWork ||
            Supplied()!=(Waiting?12:Active?3:0) || CarriedNow()!=(Active && !Waiting?3:0) ||
            CarriedNow()!=Worker->CargoItems.FindRef(Material) || TableStock()!=(Active && !Waiting?8:2))
            return Finish(false,TEXT("crew-source"));
        LastCarry=CarriedNow();LastDelivery=Supplied();Loads=(LastCarry+LastDelivery)/3;
        StandStamina=Pet->Stamina;OldProgress=Site->ConstructionWork;NorthWorker=LastP;
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_SOURCE PASS step=%d version=%d table=%d bag=%d held=%d paid=%d work=%.2f worker=%s"),
            int32(Step),Source->FormatVersion,TableStock(),InBag(),LastCarry,LastDelivery,OldProgress,*LastP.ToString());
        return true;
    }

    bool SaveCrew(const TCHAR* Slot,const TCHAR* Detail)
    {
        if(!DoorAccounts() || !Hero->SaveProgress(Slot))return Finish(false,TEXT("crew-save"));
        const auto* Snapshot=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        const auto* Door=Snapshot?Snapshot->HomeModules.FindByPredicate([this](const auto& R){return R.Id==NorthRecord.Id;}):nullptr;
        if(!Door || Snapshot->FormatVersion!=FrontierCurrentSaveVersion || !FConstructionSupply::ValidSources(*Snapshot) ||
            Door->ConstructionWork!=Site->ConstructionWork || Door->StoredItems.FindRef(Material)!=Supplied() ||
            Door->DoorState!=Site->DoorState || Door->bUnderConstruction!=Site->bUnderConstruction ||
            Door->ConstructionOriginalDefinition.Get()!=Site->ConstructionOriginalDefinition || Door->PaidMaterials!=Site->PaidMaterials ||
            Door->Definition.Get()!=Site->Definition || Door->FloorId!=NorthRecord.FloorId)
            return Finish(false,TEXT("crew-snapshot"));
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_SAVE PASS version=%d same=1 modules=%d original=%d door=%d stock=%d carried=%d paid=%d bag=%d"),
            Snapshot->FormatVersion,Snapshot->HomeModules.Num(),IsDoorJob(),Site->DoorState,TableStock(),CarriedNow(),Supplied(),InBag());
        return Finish(true,Detail);
    }

    bool TransferBatch(int32 Keep=0)
    {
        const int32 Held=CarriedNow(),Paid=Supplied();
        if(!BoundWorker() || Paid<LastDelivery || Site->ConstructionWork<OldProgress ||
            (Site->ConstructionWork>0 && Paid!=12) || Paid+Held+TableStock()!=14-Keep || InBag()!=Keep)return false;
        if(Held>LastCarry)
        {
            if(LastCarry || Loads>=4 || Held!=3 || Paid!=LastDelivery || Pet->GetDistanceTo(Craft.Get())>221 ||
                TableStock()!=14-Keep-3*(Loads+1))return false;
            ++Loads;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_TAKE PASS batch=%d held=3 stock=%d dist=%.1f"),Loads,TableStock(),Pet->GetDistanceTo(Craft.Get()));
        }
        if(Paid!=LastDelivery || Held<LastCarry)
        {
            if(LastCarry!=3 || Held || Paid!=LastDelivery+3 || Pet->GetDistanceTo(Site.Get())>221)return false;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_DROP PASS paid=%d held=0 stock=%d dist=%.1f"),Paid,TableStock(),Pet->GetDistanceTo(Site.Get()));
        }
        LastCarry=Held;LastDelivery=Paid;OldProgress=Site->ConstructionWork;
        return true;
    }

    bool OrderDoor(bool LeaveGap=false)
    {
        const int32 Keep=LeaveGap?3:0;
        if(Phase<6 && !WaitInside())return Finish(false,TEXT("crew-worker-left"));
        if(Phase==-1)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(BenchAim());
            if(!CheckNorthRoute(true) || Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::C) ||
                !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetWorkshop()!=Craft.Get() ||
                Hero->Storage->GetSelection()!=int32(Material) || !CFInputQA::Press(Hero,EKeys::Right) ||
                InBag() || TableStock()!=14 || !DoorAccounts())return Finish(false,TEXT("crew-stock"));
            for(int32 I=0;I<Keep;++I)
                if(!CFInputQA::Press(Hero,EKeys::BackSpace) || InBag()!=I+1 || TableStock()!=13-I || !DoorAccounts())
                    return Finish(false,TEXT("duo-set-aside"));
            Phase=0;Photo(LeaveGap?TEXT("DuoStock"):TEXT("CrewBench"),BenchAim());return true;
        }
        if(Phase==0)
        {
            if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || !CFInputQA::Press(Hero,EKeys::V) ||
                Hero->GetConstructionSupply()!=Craft.Get() || !Hero->GetDeliverySelectionStatus().Contains(LeaveGap?TEXT("可用9 | 委托留2"):TEXT("可用12 | 委托留2")))
                return Finish(false,TEXT("crew-select"));
            return Plan(FVector(0,-100,60),1) || Finish(false,TEXT("crew-look"));
        }
        if(Phase<=2)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("crew-walk"));
            if(!R)return true;
            if(Phase==1)
            {
                if(!ChooseWorker())return Finish(false,TEXT("crew-worker"));
                return Plan(FVector(-210,-66,40),2) || Finish(false,TEXT("crew-back"));
            }
            if(!SelectLeaf())return Finish(false,TEXT("crew-part"));
            Shift(true);At=LastTime;Phase=3;return true;
        }
        if(Phase==3 || Phase==4)
        {
            Face(DoorAim());
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("crew-modifier"));
            if(LastTime-At>4 || !CFInputQA::Press(Hero,EKeys::Insert) || InBag()!=Keep || TableStock()!=14-Keep)
                return Finish(false,TEXT("crew-confirm"));
            if(Phase==3)
            {
                if(!Opened() || !Hero->Feedback.Contains(TEXT("需12份材料")) || !Hero->Feedback.Contains(TEXT("完工退料4份")))
                    return Finish(false,TEXT("crew-price"));
                Phase=4;if(!LeaveGap)Photo(TEXT("CrewPrice"),DoorAim());return true;
            }
            Shift(false);
            if(!Hero->Feedback.Contains(TEXT("料源已选")) || !IsDoorJob() || Site->ConstructionCrateId.IsValid() ||
                Supplied() || !CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive() || !DoorAccounts() ||
                !Site->ConstructionStatus(Hero).Contains(LeaveGap?TEXT("所选台还差3份材料"):TEXT("所选台备料充足")))
                return Finish(false,TEXT("crew-plan"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_PLAN PASS open=1 table=%d keep=2 spent=0 old=8 new=12"),TableStock());
            Phase=5;if(!LeaveGap)Photo(TEXT("CrewPlan"),DoorAim());return true;
        }
        if(Phase==5)
        {
            Face(DoorAim());
            if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                AHomeModule::TraceDoor(Hero) || AHomeModule::TraceConstruction(Hero)!=Site.Get() ||
                !CFInputQA::Press(Hero,EKeys::E) || !BoundWorker())return Finish(false,TEXT("crew-dispatch"));
            At=LastTime;Phase=6;NorthWorker=LastP;StandStamina=Pet->Stamina;
            return true;
        }
        if(!TransferBatch() || LastTime-At>35 || OldProgress || LastDelivery>3)return Finish(false,TEXT("crew-haul"));
        if(!Crossed && NorthWorker.Y< -200 && LastP.Y>=-200)
        {
            const double X=NorthWorker.X+(LastP.X-NorthWorker.X)*(-200-NorthWorker.Y)/(LastP.Y-NorthWorker.Y);
            if(FMath::Abs(X)>110-Pet->GetCapsuleComponent()->GetScaledCapsuleRadius())return Finish(false,TEXT("crew-bypass"));
            Crossed=true;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_THROUGH PASS y=-200 x=%.2f"),X);
        }
        NorthWorker=LastP;
        if(Loads<2)return true;
        if(!Crossed || LastCarry!=3 || LastDelivery!=3 || TableStock()!=8 || Pet->Stamina>=StandStamina ||
            !CheckNorthRoute(true))return Finish(false,TEXT("crew-travel"));
        Face(DoorAim());
        return SaveCrew(TEXT("PatioCrewLoad"),TEXT("crew-load"));
    }

    bool UndoDoor()
    {
        // 冷启动第一帧就取消；不能先等截图导致第二批到站。
        if(Phase==-1)
        {
            const FVector PostAim(-150,-200,204);
            Face(PostAim);
            if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::X) ||
                !Hero->Feedback.Contains(TEXT("已取消装门并恢复门框")) || !Hero->Feedback.Contains(TEXT("仍携带3份")) ||
                !Opened() || !DoorAccounts() || InBag()!=3 || CarriedNow()!=3 || TableStock()!=8 || Site->DoorState ||
                Site->ConstructionSourceKind || Pet->Activity!=ECreatureActivity::Follow)return Finish(false,TEXT("crew-cancel"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_CANCEL PASS frame=1 returned=3 held=3 stock=8 task=0"));
            Phase=0;Photo(TEXT("CrewUndo"),PostAim);return true;
        }
        if(!Opened() || !DoorShape(true) || TableStock()!=8 || LastTime-At>15)return Finish(false,TEXT("crew-reverted"));
        if(Phase==0)
        {
            if(LastTime-At<1.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(true) || InBag()!=3 || CarriedNow()!=3)return Finish(false,TEXT("crew-reverted-nav"));
            Face(LastP);
            if(Hero->TraceCreature()!=Pet.Get())return true;
            if(!CFInputQA::Press(Hero,EKeys::Z) || InBag()!=6 || CarriedNow() || !DoorAccounts())
                return Finish(false,TEXT("crew-recover"));
            Phase=1;Photo(TEXT("CrewTaken"),LastP);return true;
        }
        Face(LastP);
        if(Hero->TraceCreature()!=Pet.Get() || !CFInputQA::Press(Hero,EKeys::Z) || InBag()!=6 || CarriedNow() ||
            !DoorAccounts() || Site->PaidMaterials!=8 || Site->ConstructionWork || !RoomIntact())
            return Finish(false,TEXT("crew-duplicate"));
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_RECOVER PASS bag=6 held=0 twice=0 paid=8 stock=8"));
        return SaveCrew(TEXT("PatioCrewOff"),TEXT("crew-off"));
    }

    bool WaitAtDoor()
    {
        if(!TransferBatch() || LastTime-At>40)return Finish(false,TEXT("crew-load-drift"));
        if(Phase==-1)
        {
            if(UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(true) || OldProgress>=5 || !Plan(FVector(0,-100,60),0))
                return Finish(false,TEXT("crew-go-to-sweep"));
            return true;
        }
        if(Phase==0)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("crew-to-hinge"));
            if(!R)return true;
            Phase=1;
        }
        if(LastH.Y< -150 || FMath::Abs(LastH.X)>40 || !IsDoorJob())return Finish(false,TEXT("crew-not-standing"));
        const FVector Beam(0,-200,245);
        Face(Beam);
        if(OldProgress>0 && Phase==1)
        {
            if(Loads!=4 || LastDelivery!=12 || LastCarry || TableStock()!=2 || OldProgress>=6 ||
                !CheckNorthRoute(true) || !StockReady() || Pet->Stamina>=StandStamina ||
                AHomeModule::TraceConstruction(Hero)!=Site.Get())return Finish(false,TEXT("crew-progress"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_WORK PASS batches=4 paid=12 table=2 reserve=2 open=1"));
            Phase=2;Photo(TEXT("CrewBuild"),Beam);return true;
        }
        if(OldProgress<6)return true;

        if(!Pet->Construction->GetFinishWaitReason().Contains(TEXT("退开后自动装门")) ||
            Site->ClearsCompletedPawn(Hero,LastH) || !Site->ClearsCompletedPawn(Pet.Get(),LastP) ||
            Pet->Construction->IsWorking() || !Site->ConstructionStatus(Hero).Contains(TEXT("等待完工")))
            return Finish(false,TEXT("crew-no-wait"));
        if(Phase==2)
        {
            StandStamina=Pet->Stamina;PreviousNutrition=Pet->Nutrition;
            Phase=3;At=LastTime;Photo(TEXT("CrewWait"),Beam);return true;
        }
        if(!FMath::IsNearlyEqual(StandStamina,Pet->Stamina))return Finish(false,TEXT("crew-fatigue"));
        if(LastTime-At<3)return true;
        if(PreviousNutrition<=Pet->Nutrition || !CheckNorthRoute(true) || Phase!=3)return Finish(false,TEXT("crew-idle"));
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_WAIT PASS blocked=1 open=1 work=6 stock=2 held=0 paid=12 bag=0 stamina=1 nutrition=1"));
        return SaveCrew(TEXT("PatioCrewWait"),TEXT("crew-wait"));
    }

    bool ClearDoor()
    {
        if(!StockReady() || LastTime-At>25)return Finish(false,TEXT("crew-finish-clock"));
        if(Phase==-1)
        {
            if(!IsDoorJob() || !BoundWorker() || !FMath::IsNearlyEqual(StandStamina,Pet->Stamina) ||
                Site->ConstructionWork!=6 || Supplied()!=12 || InBag() || Site->ClearsCompletedPawn(Hero,LastH))
                return Finish(false,TEXT("crew-wait-lost"));
            if(LastTime-At<3)return true;
            if(!CheckNorthRoute(true) || !Pet->Construction->GetFinishWaitReason().Contains(TEXT("退开后自动装门")) ||
                !Plan(FVector(0,-425,60),0))return Finish(false,TEXT("crew-stand"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_RESTORED PASS work=6 stock=2 open=1 held=0 paid=12 bag=0"));
            return true;
        }
        if(IsDoorJob())
        {
            if(!BoundWorker() || Supplied()!=12 || InBag() || Site->ConstructionWork!=6)return Finish(false,TEXT("crew-early-spend"));
        }
        else if(!Fitted || Site->DoorState!=1 || !Site->ClearsCompletedPawn(Hero,LastH) ||
            !Site->ClearsCompletedPawn(Pet.Get(),LastP) || Pet->Activity!=ECreatureActivity::Follow || Site->PaidMaterials!=12 ||
            InBag()!=4 || CarriedNow() || Supplied())return Finish(false,TEXT("crew-bad-settle"));
        if(Phase==0)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("crew-walk-clear"));
            if(!R)return true;
            if(LastH.Y> -350 || HeroTravel<245)return Finish(false,TEXT("crew-player-out"));
            Phase=1;At=LastTime;
        }
        Face(FVector(0,-200,100));
        if(IsDoorJob())return LastTime-At<2 || Finish(false,TEXT("crew-no-finish"));
        if(!Finished)
        {
            if(!Hero->Feedback.Contains(TEXT("门框退料4份")))return Finish(false,TEXT("crew-refund-info"));
            Finished=true;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_FITTED PASS same=1 paid=12 refund=4 roof=1 closed=1 worker=1 travel=%.1f"),HeroTravel);
            Photo(TEXT("CrewFitted"),FVector(0,-200,100));return true;
        }
        if(LastTime-At<3)return true;
        if(!SealedRoute() || InBag()!=4 || !Fitted || !StockReady() || AHomeModule::TraceDoor(Hero)!=Site.Get())
            return Finish(false,TEXT("crew-not-closed"));
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_SEALED PASS nav=0 stock=2 single=1"));
        return SaveCrew(TEXT("PatioCrewDone"),TEXT("crew-done"));
    }

    bool CookAfterDoor()
    {
        if(LastTime-At>45 || InBag()!=4 || !Fitted || West->DoorState!=1)return Finish(false,TEXT("crew-open-limit"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(FVector(0,-200,100));
            if(!SealedRoute() || AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Site->DoorState!=2 || !DoorShape(true) || !StockReady())return Finish(false,TEXT("crew-open"));
            Phase=0;At=LastTime;Photo(TEXT("CrewOpen"),FVector(0,-200,100));return true;
        }
        if(Phase==0)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(true) || !Plan(FVector(0,-92,60),1))return Finish(false,TEXT("crew-reopen-nav"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_REOPEN PASS nav=1 leaf=2 stock=2 bag=4"));
            return true;
        }
        if(Phase==1 || Phase==2)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("crew-exit"));}
            if(!R)return true;
            if(Phase==1)
            {
                if(LastH.Y< -115 || HeroTravel<245)return Finish(false,TEXT("crew-not-outside"));
                return Plan(FVector(-195,-70,60),2) || Finish(false,TEXT("crew-to-bench"));
            }
            // 走到台旁时伙伴仍在跟随，可能恰好从遮挡物后方经过。先用准星跟上，单选键只按一次。
            Phase=4;At=LastTime;
        }
        if(Phase==4)
        {
            Face(LastP);
            const FVector Eye=Hero->FirstPersonCamera->GetComponentLocation();
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(CrewSelect),false,Hero);
            World->LineTraceSingleByChannel(Hit,Eye,LastP,ECC_Visibility,Params);
            auto* Aimed=Hero->TraceCreature();
            if(LastTime==At || LastTime-At>3 || Aimed==Pet.Get())
                UE_LOG(LogTemp,Display,TEXT("CF_CREW_AIM dt=%.3f hero=%s worker=%s hit=%s at=%s trace=%s"),
                    LastTime-At,*Eye.ToString(),*LastP.ToString(),*GetNameSafe(Hit.GetActor()),*Hit.ImpactPoint.ToString(),*GetNameSafe(Aimed));
            if(LastTime-At>3 || Pet->Activity!=ECreatureActivity::Follow || Craft->CraftWork ||
                !StockReady() || !Site.IsValid() || Site->DoorState!=2)return Finish(false,TEXT("crew-worker-view"));
            if(Aimed!=Pet.Get() || Hit.GetActor()!=Pet.Get())return true;
            if(!ChooseWorker())return Finish(false,TEXT("crew-find-worker"));
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_SELECT PASS visible=1 single=1 elapsed=%.3f"),LastTime-At);
            Face(BenchAim());
            if(Hero->TraceFacility()!=Craft.Get() || !StockReady() || !CFInputQA::Press(Hero,EKeys::E) || Pet->WorkSite!=Craft.Get() ||
                Pet->Activity!=ECreatureActivity::Work || Pet->Construction->GetSite() || Craft->CraftWork)
                return Finish(false,TEXT("crew-cook"));
            Phase=3;StandStamina=Pet->Stamina;return true;
        }
        if(!FinalMeal())
        {
            if(Site->DoorState!=2 || Craft->CraftWork<OldProgress || Pet->WorkSite!=Craft.Get() ||
                Pet->Activity!=ECreatureActivity::Work || (Craft->CraftWork>0 && Pet->GetDistanceTo(Craft.Get())>220))
                return Finish(false,TEXT("crew-cooking"));
            OldProgress=Craft->CraftWork;
            if(OldProgress>=2)Photo(TEXT("CrewCook"),BenchAim());
            return true;
        }
        if(OldProgress<7 || Pet->Stamina>=StandStamina || TableStock() || CarriedNow() ||
            HeroTravel<400 || !DoorAccounts())return Finish(false,TEXT("crew-product"));
        if(Photo(TEXT("CrewMeal"),BenchAim()))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_COOK PASS stock=0 food=1 xp=35 bag=4 paid=12"));
        return SaveCrew(TEXT("PatioCrewMeal"),TEXT("crew-meal"));
    }

    bool RejectBadDoor()
    {
        if(!IsDoorJob() || !BoundWorker() || !Hero->SaveProgress(TEXT("PatioCrewSafe")))return Finish(false,TEXT("crew-fault-source"));
        auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("PatioCrewSafe"),0));
        TArray<uint8> Before;
        if(!Source || !UGameplayStatics::LoadDataFromSlot(Before,TEXT("PatioCrewSafe"),0))
            return Finish(false,TEXT("crew-before"));
        for(int32 I=0;I<11;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Source,GetTransientPackage());
            auto* D=Bad->HomeModules.FindByPredicate([this](const auto& R){return R.Id==NorthRecord.Id;});
            auto* T=Bad->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;});
            if(!D || !T)return Finish(false,TEXT("crew-fault-bind"));
            switch(I)
            {
                case 0:Bad->FormatVersion=40;break;
                case 1:D->DoorState=2;break;
                case 2:D->DoorState=0;break;
                case 3:D->ConstructionOriginalDefinition=UHomeModuleDefinition::LoadDefault(EHomeModuleKind::Wall);break;
                case 4:D->ConstructionOriginalDefinition=UHomeModuleDefinition::LoadDefault(EHomeModuleKind::Window);break;
                case 5:D->ConstructionOriginalDefinition=D->Definition;break;
                case 6:D->PaidMaterials=0;break;
                case 7:D->ConstructionWork=3;break;
                case 8:D->StoredItems.Add(Material,10);break;
                case 9:T->Transform=Connected();break;
                case 10:D->ConstructionCrateId=FarmId;break;
            }
            TArray<uint8> After;
            if(!UGameplayStatics::SaveGameToSlot(Bad,TEXT("CrewFault"),0) || Hero->LoadProgress(TEXT("CrewFault")) ||
                !Site.IsValid() || !Pet.IsValid() || !Craft.IsValid() || !BoundWorker() || !DoorAccounts() ||
                !Hero->SaveProgress(TEXT("CrewAfterFault")) || !UGameplayStatics::LoadDataFromSlot(After,TEXT("CrewAfterFault"),0) ||
                Before!=After)
            {
                UE_LOG(LogTemp,Display,TEXT("CF_CREW_BAD index=%d"),I);
                return Finish(false,TEXT("crew-unsafe-read"));
            }
        }
        for(int32 I=0;I<3;++I)
        {
            auto* Frame=Site->ConstructionOriginalDefinition.Get();
            if(I==0)Site->DoorState=2;
            if(I==1)Site->ConstructionOriginalDefinition=UHomeModuleDefinition::LoadDefault(EHomeModuleKind::Wall);
            if(I==2)Site->ConstructionWork=5;
            const bool RefusedSave=!Hero->SaveProgress(TEXT("PatioCrewSafe")) && Hero->Feedback.Contains(TEXT("原存档未覆盖"));
            Site->DoorState=1;Site->ConstructionOriginalDefinition=Frame;Site->ConstructionWork=0;
            TArray<uint8> After;
            if(!RefusedSave || !UGameplayStatics::LoadDataFromSlot(After,TEXT("PatioCrewSafe"),0) || Before!=After ||
                !DoorAccounts() || !BoundWorker())return Finish(false,TEXT("crew-unsafe-write"));
        }
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_BAD PASS read=11 write=3 unchanged=1"));
        return Finish(true,TEXT("crew-fault"));
    }

    bool TryWest()
    {
        if(!Fitted || Site->DoorState!=1 || InBag()!=4 || !StockReady() || HeroTravel>5 || LastTime-At>32 ||
            Pet->Activity!=ECreatureActivity::Follow)return Finish(false,TEXT("crew-west-drift"));
        if(Phase==-1)
        {
            if(LastTime-At<3 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(FVector(-200,-400,115));
            if(!SealedRoute() || AHomeModule::TraceDoor(Hero)!=West.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                West->DoorState!=2)return Finish(false,TEXT("crew-west-unlock"));
            House[WestIndex].DoorState=2;
            NorthWorker=LastP;Phase=0;At=LastTime;StartWalk=PetTravel;
            return true;
        }
        if(!Crossed && NorthWorker.X< -200 && LastP.X>=-200 && LastP.Y< -250)
        {
            const double Y=NorthWorker.Y+(LastP.Y-NorthWorker.Y)*(-200-NorthWorker.X)/(LastP.X-NorthWorker.X);
            if(FMath::Abs(Y+400)>110-Pet->GetCapsuleComponent()->GetScaledCapsuleRadius())return Finish(false,TEXT("crew-west-bypass"));
            Crossed=true;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_WEST_CROSS PASS north=1 west=2 x=-200 y=%.1f travel=%.1f"),Y,PetTravel-StartWalk);
        }
        NorthWorker=LastP;
        if(!Crossed || LastP.X< -135 || LastP.Y> -252 || LastP.Y< -545 || Pet->GetDistanceTo(Hero)>220)return true;
        if(PetTravel-StartWalk<300 || !CheckNorthRoute(false))return Finish(false,TEXT("crew-west-nav"));
        UE_LOG(LogTemp,Display,TEXT("CF_CREW_WEST PASS inside=1 follow=1 stock=2 bag=4"));
        return SaveCrew(TEXT("PatioCrewWest"),TEXT("crew-west"));
    }

    bool TickCrew()
    {
        if(!CheckMovement())return false;
        if(!DoorAccounts())return Finish(false,TEXT("crew-ledger"));
        if(LastTime>=NextLog)
        {
            NextLog=LastTime+1;
            UE_LOG(LogTemp,Display,TEXT("CF_CREW_TRACE phase=%d step=%d hero=%s worker=%s door=%d work=%.3f stock=%d held=%d paid=%d bag=%d wait=%s"),
                Phase,int32(Step),*LastH.ToString(),*LastP.ToString(),Site->DoorState,Site->ConstructionWork,TableStock(),
                CarriedNow(),Supplied(),InBag(),*Pet->Construction->GetFinishWaitReason());
        }
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Step==EStep::Carry)return OrderDoor();
        if(Step==EStep::Undo)return UndoDoor();
        if(Step==EStep::Wait)return WaitAtDoor();
        if(Step==EStep::FinishDoor)return ClearDoor();
        if(Step==EStep::Open)return CookAfterDoor();
        if(Step==EStep::Fault)return RejectBadDoor();
        if(Step==EStep::WestOnly)return TryWest();
        return Finish(false,TEXT("crew-mode"));
    }
};
