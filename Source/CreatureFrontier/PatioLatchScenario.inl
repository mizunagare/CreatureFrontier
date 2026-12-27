// 从北门晚餐后的旧档连续接力，西侧已有木门，北侧仍是开放门框。
// 验收只驱动角色输入，按持久身份追踪房屋、伙伴、委托和库存。
struct FPatioLatch : FPatioPassage
{
    enum class EStage {Wood,Move,Fit,Open,Finish,Cancel,Take};
    EStage Stage=EStage::Wood;
    TWeakObjectPtr<AHomeModule> West;
    static FTransform SideBench(){return FTransform(FRotator::ZeroRotator,FVector(-400,-200,-15),FVector(2,1,.7));}
    bool Moved=false,Fitted=false,Finished=false;
    int32 WestIndex=INDEX_NONE;

    bool RoomIntact()const
    {
        if(!West.IsValid() || !Site.IsValid() || West->DoorState!=House[WestIndex].DoorState ||
            Site->FloorId!=NorthRecord.FloorId || Site->PersistentId!=NorthRecord.Id || Site->bUnderConstruction ||
            !Site->GetActorTransform().Equals(NorthRecord.Transform,.01) || Site->ConstructionOriginalDefinition ||
            !Site->PaidExtraItems.IsEmpty() || Site->ConstructionCrateId.IsValid() || Site->ConstructionWork!=0 ||
            Site->StorageInventory->Count(Material))return false;
        if(!Fitted)return Opened() && CheckWalls() && DoorShape(true);
        auto Layout=HomeLayout::Collect(World);
        FString Why;
        return HomeLayout::Validate(Layout,Why) && Layout.RemoveAll([this](const auto& R){return R.Id==NorthRecord.Id;})==1 &&
            HouseMatches(Layout,0) && Site->GetKind()==EHomeModuleKind::Door && Site->PaidMaterials==12 &&
            (Site->DoorState==1 || Site->DoorState==2) && DoorShape(Site->DoorState==2);
    }

    bool Ledger()
    {
        if(!Reed.IsValid() || !Supply.IsValid() || !Post.IsValid() || !Trough.IsValid() || Trough->PersistentId!=TroughId ||
            Post->PersistentId!=PostId || !CheckPatio() || !RoomIntact() || Farmer->Experience!=50 || Farm->Crop->IsOccupied() ||
            Farm->StoredFood || Trough->StoredFood || Farmer->CarriedFood || Farmer->Cargo->Count() || Farmer->CarriedSeeds ||
            Pet->CarriedFood || Pet->CarriedSeeds || Pet->GetCraftReturnPost() || Pet->Cargo->HasOrder() || Pet->Cargo->Count() ||
            Pet->GetFieldResource() || Crate->StorageInventory->Count(Material) || Supply->Remaining!=4 || Reed->Remaining!=5 ||
            !Craft->GetActorTransform().Equals(Moved?SideBench():Connected(),.1) || Craft->CraftInventory->Count(Fiber) ||
            Craft->CraftInventory->Count(Seeds) || Hero->Inventory->Count(Fiber) || Hero->Inventory->Count(Seeds) ||
            (Stage!=EStage::Take && Hero->Inventory->Count(Food)) || Brush->Remaining<5 || Brush->Remaining>18)return false;
        const int32 Meals=Craft->CraftInventory->Count(Food)+Hero->Inventory->Count(Food);
        // 从旧门框的八份实付出发；改装时旧料折损四份，新门实付十二份。
        return Meals>=0 && Meals<=1 && Pet->Experience==34+Meals &&
            Brush->Remaining+Hero->Inventory->Count(Material)+Craft->CraftInventory->Count(Material)+2*Meals+
            Site->PaidMaterials+(Fitted?4:0)==27;
    }

    bool BindRoom()
    {
        WestIndex=House.IndexOfByPredicate([](const auto& R){return R.Definition->Kind==EHomeModuleKind::Door &&
            R.Transform.GetLocation().Equals(FVector(-200,-400,-30),.01);});
        if(WestIndex==INDEX_NONE || !BindNorth())return Finish(false,TEXT("latch-house"));
        for(TActorIterator<AHomeModule> It(World);It;++It)
            if(!It->bPreview && !It->bStaged && It->PersistentId==House[WestIndex].Id)West=*It;
        TroughId=Trough->PersistentId;PostId=Post->PersistentId;
        return true;
    }

    bool StartLatch()
    {
        const auto* Args=FCommandLine::Get();
        if(FParse::Param(Args,TEXT("CFLatchMove")))Stage=EStage::Move;
        if(FParse::Param(Args,TEXT("CFLatchFit")))Stage=EStage::Fit;
        if(FParse::Param(Args,TEXT("CFLatchOpen")))Stage=EStage::Open;
        if(FParse::Param(Args,TEXT("CFLatchFinish")))Stage=EStage::Finish;
        if(FParse::Param(Args,TEXT("CFLatchCancel")))Stage=EStage::Cancel;
        if(FParse::Param(Args,TEXT("CFLatchTake")))Stage=EStage::Take;
        Moved=Stage!=EStage::Wood && Stage!=EStage::Move;
        Fitted=Moved && Stage!=EStage::Fit;
        if(!BindRoom())return false;
        const bool First=Stage==EStage::Wood;
        const bool Done=Stage==EStage::Take;
        if(!Ledger() || Hero->HasDeliverySelection() || West->DoorState!=(First?2:1) ||
            Site->DoorState!=(Fitted?(Stage==EStage::Finish?2:1):0) ||
            Craft->CraftInventory->Count(Material)!=((First || Done)?0:2) || Hero->Inventory->Count(Material)!=(First?1:Fitted?4:12) ||
            Brush->Remaining!=(First?18:5) || Pet->Experience!=(Done?35:34) || Pet->bResumeWorkAfterRest ||
            (Done?!FinalMeal():First?(Pet->Activity!=ECreatureActivity::Follow || Pet->WorkSite || !Craft->CraftRecipeId.IsNone()):
                (Pet->Activity!=(Fitted?ECreatureActivity::Work:ECreatureActivity::Rest) ||
                 Pet->WorkSite!=(Fitted?Craft.Get():Trough.Get()) || !StockReady())))
            return Finish(false,TEXT("latch-source"));
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Grower=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;}):nullptr;
        const auto* Table=Source?Source->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;}):nullptr;
        if(!Worker || !Grower || !Table || Table->CraftWork!=Craft->CraftWork || Table->CraftRecipe!=Craft->CraftRecipeId ||
            !Table->CraftStock.OrderIndependentCompareEqual(Craft->CraftInventory->GetStacks()) ||
            Worker->WorkSiteId!=(Pet->WorkSite?Pet->WorkSite->PersistentId:FGuid()) || Worker->Activity!=Pet->Activity ||
            !Worker->Transform.GetLocation().Equals(LastP,.1) ||
            !Source->PlayerTransform.GetLocation().Equals(LastH,.1) || !Grower->Transform.GetLocation().Equals(LastFarmer,.1) ||
            !FMath::IsNearlyEqual(Worker->Stamina,Pet->Stamina) || !FMath::IsNearlyEqual(Worker->Nutrition,Pet->Nutrition) ||
            !FMath::IsNearlyEqual(Grower->Nutrition,Farmer->Nutrition) || (Stage==EStage::Finish?
                (Craft->CraftWork<=0 || Craft->CraftWork>=8):Craft->CraftWork!=0))return Finish(false,TEXT("latch-snapshot"));
        StandStamina=Pet->Stamina;
        OldProgress=Craft->CraftWork;
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_SOURCE PASS stage=%d north=%s west=%d table=%s worker=%s work=%.5f"),
            int32(Stage),*NorthRecord.Id.ToString(),West->DoorState,*CraftId.ToString(),*PetId.ToString(),OldProgress);
        return true;
    }

    bool StockReady()const
    {
        const auto* Recipe=Craft->ReadyCraftRecipe(Hero);
        return Recipe && Recipe->Output==Food && Recipe->OutputAmount==1 && Recipe->Inputs.FindRef(Material)==2 &&
            Craft->bCraftUsesLocalStock && Craft->CraftInventory->Count(Material)==2;
    }

    bool WaitInside()const
    {
        return Pet->Activity==ECreatureActivity::Rest && Pet->WorkSite==Trough.Get() &&
            !Pet->bResumeWorkAfterRest && LastP.Y< -225 && FMath::Abs(LastP.X)<200;
    }

    bool SaveChapter(const TCHAR* Name,const TCHAR* Why)
    {
        if(!Ledger() || !Hero->SaveProgress(Name))return Finish(false,TEXT("latch-save"));
        return Finish(true,Why);
    }

    bool GatherWood()
    {
        if(Phase==-1)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!ChooseWorker())return Finish(false,TEXT("latch-choose"));
            Face(Trough->GetActorLocation()+FVector(0,0,30));
            if(Hero->TraceFacility()!=Trough.Get() || !CFInputQA::Press(Hero,EKeys::T) || !WaitInside())
                return Finish(false,TEXT("latch-rest"));
            return Plan(FVector(-484,-400,40),0) || Finish(false,TEXT("latch-west-path"));
        }
        if(!WaitInside())return Finish(false,TEXT("latch-left-home"));
        if(Phase==3)
        {
            Face(Brush->GetActorLocation());
            if(!Hero->Gathering->IsGathering())return Finish(false,TEXT("latch-cut"));
            if(Brush->Remaining>5)return true;
            if(!CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Material)!=14)
                return Finish(false,TEXT("latch-wood-count"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_CUT PASS picked=13 bag=14 left=5"));
            return Plan(FVector(-248,0,40),4) || Finish(false,TEXT("latch-return-path"));
        }
        if(Phase==5)return SaveChapter(TEXT("PatioDoorStock"),TEXT("latch-stock"));
        const int32 R=Move();
        if(R<0){TraceEntrance();return Finish(false,TEXT("latch-walk"));}
        if(!R)return true;
        if(Phase==0)
        {
            Face(FVector(-200,-400,245));
            if(AHomeModule::TraceDoor(Hero)!=West.Get() || !CFInputQA::Press(Hero,EKeys::E) || West->DoorState!=1)
                return Finish(false,TEXT("latch-west-shut"));
            House[WestIndex].DoorState=1;
            return Plan(FVector(-276,-100,40),1) || Finish(false,TEXT("latch-bend"));
        }
        if(Phase==1)return Plan(Brush->GetActorLocation()+FVector(160,150,40),2) || Finish(false,TEXT("latch-brush"));
        if(Phase==2)
        {
            Face(Brush->GetActorLocation());
            if(Hero->TraceResource()!=Brush.Get() || !Brush->CanReach(Hero,300) || !CFInputQA::Press(Hero,EKeys::M) ||
                !Hero->Gathering->IsGathering())return Finish(false,TEXT("latch-gather"));
            Phase=3;return true;
        }
        const auto* Catalog=UCraftingCatalog::Load();
        const auto* Recipe=Catalog?Catalog->Recipes.FindByPredicate([](const auto& It)
            {return It.Output==Food && It.OutputAmount==1 && It.Inputs.FindRef(Material)==2;}):nullptr;
        if(!Recipe || !QueueTableOrder(Recipe->Id))return Finish(false,TEXT("latch-order"));
        Face(TableAim());
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
            Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Storage->GetSelection()!=int32(Material) ||
            !CFInputQA::Press(Hero,EKeys::Enter) || !CFInputQA::Press(Hero,EKeys::Enter) ||
            !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || !StockReady() ||
            Hero->Inventory->Count(Material)!=12 || Craft->CraftWork!=0)return Finish(false,TEXT("latch-stock-in"));
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_STOCK PASS west=1 rest=1 table=2 bag=12 work=0"));
        Phase=5;Photo(TEXT("LatchStock"),TableAim());return true;
    }

    FVector DoorAim()const{return FVector(-150,-200,160);}
    FVector BenchAim()const{return Craft->GetActorLocation()+FVector(0,0,25);}

    bool SelectLeaf()
    {
        Face(DoorAim());
        if(!CFInputQA::Press(Hero,EKeys::B) || !CFInputQA::Press(Hero,EKeys::Eight))return false;
        for(int32 I=0;Hero->HomeBuilding->Selected!=EHomeModuleKind::Door && I<int32(EHomeModuleKind::Count);++I)
            if(!CFInputQA::Press(Hero,EKeys::V))return false;
        return Hero->HomeBuilding->Selected==EHomeModuleKind::Door;
    }

    bool ShiftTable()
    {
        if(!WaitInside() || !StockReady() || Craft->CraftWork!=0 || Hero->Inventory->Count(Material)!=12)
            return Finish(false,TEXT("latch-move-ledger"));
        if(Phase==-1)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!SelectLeaf() || !CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("直接替换")))
                return Finish(false,TEXT("latch-aim"));
            Phase=0;Photo(TEXT("LatchPrice"),DoorAim());return true;
        }
        if(Phase==0)
        {
            if(!CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("制作台挡住门扇")) ||
                !Ledger() || !StockReady() || !Opened() || Hero->Inventory->Count(Material)!=12)
                return Finish(false,TEXT("latch-occupied"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_OCCUPIED PASS frame=1 table=2 bag=12 work=0"));
            Phase=1;Photo(TEXT("LatchBusy"),DoorAim());return true;
        }
        const FVector GroundAim(-400,-200,-50);
        if(Phase==1)
        {
            Shift(true);At=LastTime;Phase=4;return true;
        }
        if(Phase==4)
        {
            Face(DoorAim());
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("latch-crew-shift"));
            if(!CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("伙伴装门")) ||
                !CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("制作台挡住门扇")) ||
                !Ledger() || !StockReady() || !Opened() || Hero->Inventory->Count(Material)!=12)
                return Finish(false,TEXT("latch-crew-block"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_CREW_BLOCK PASS frame=1 table=2 bag=12 work=0"));
            Shift(false);At=LastTime;Phase=5;return true;
        }
        if(Phase==5)
        {
            if(CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("latch-crew-release"));
            if(!CFInputQA::Press(Hero,EKeys::B) || !LiftBench())return Finish(false,TEXT("latch-lift"));
            Face(GroundAim);
            Hero->Building->TickComponent(0,LEVELTICK_All,nullptr);
            FString Why;
            const bool Allowed=Hero->Building->ValidatePlacement(SideBench(),Why);
            if(!Allowed || !Hero->Building->GetPlacementTransform().Equals(SideBench(),.1))
            {
                UE_LOG(LogTemp,Display,TEXT("CF_LATCH_POSITION pose=%s allowed=%d why=%s"),*Hero->Building->GetPlacementTransform().ToString(),Allowed,*Why);
                return Finish(false,TEXT("latch-preview"));
            }
            Phase=2;Photo(TEXT("LatchPreview"),GroundAim);return true;
        }
        if(Phase==2)
        {
            if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton) || Hero->Building->IsRelocating())
                return Finish(false,TEXT("latch-place"));
            Moved=true;
            if(!Ledger() || !StockReady() || Craft->PersistentId!=CraftId || Craft->CraftWork!=0 || Craft->GetDistanceTo(Post.Get())>1000)
                return Finish(false,TEXT("latch-carried-order"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_MOVED PASS same=1 stock=2 work=0 post=%.2f"),Craft->GetDistanceTo(Post.Get()));
            Phase=3;Photo(TEXT("LatchMoved"),BenchAim());return true;
        }
        return SaveChapter(TEXT("PatioDoorClear"),TEXT("latch-clear"));
    }

    bool OrderedInside()const
    {
        return Pet->WorkSite==Craft.Get() && Pet->Activity==ECreatureActivity::Work && !Pet->bResumeWorkAfterRest &&
            StockReady() && Craft->CraftWork==0 && Pet->Experience==34 && FMath::IsNearlyEqual(Pet->Stamina,StandStamina) &&
            LastP.Y< -225 && LastP.Y> -600 && FMath::Abs(LastP.X)<200 && West->DoorState==1 && Site->DoorState==1;
    }

    bool SealedRoute()const
    {
        if(UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World) || !DoorShape(false))return false;
        for(auto* Actor:{static_cast<ACharacter*>(Hero),static_cast<ACharacter*>(Pet.Get())})
        {
            auto* NavPath=UNavigationSystemV1::FindPathToLocationSynchronously(World,FVector(-20,-455,-30),FVector(0,-125,-30),Actor);
            if(NavPath && NavPath->IsValid() && !NavPath->IsPartial())return false;
        }
        return true;
    }
    bool Sealed()const{return SealedRoute() && Craft->CraftStatus().Contains(TEXT("伙伴暂时到不了"));}

    bool FitLeaf()
    {
        if(!StockReady() || Craft->CraftWork!=0 || (Phase<4 && !WaitInside()))
            return Finish(false,TEXT("latch-fit-ledger"));
        if(Phase==-1)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(0,-100,60),0) || Finish(false,TEXT("latch-view"));
        }
        if(Phase<=1)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("latch-look-walk"));}
            if(!R)return true;
            if(Phase==0)
            {
                if(!ChooseWorker())return Finish(false,TEXT("latch-worker"));
                return Plan(FVector(-210,-66,40),1) || Finish(false,TEXT("latch-step-back"));
            }
            if(!SelectLeaf())return Finish(false,TEXT("latch-select-door"));
            Shift(true);Phase=5;At=LastTime;return true;
        }
        if(Phase==5)
        {
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("latch-shift-input"));
            // 报价后松开修饰键，下一次只应显示直接改装报价，不能沿用伙伴委托的二次确认。
            if(!CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("伙伴装门")) ||
                !Hero->Feedback.Contains(TEXT("完工退料4份")) || !Hero->Feedback.Contains(TEXT("需12份材料")) || !Opened() ||
                !Ledger() || Hero->Inventory->Count(Material)!=12)return Finish(false,TEXT("latch-shift"));
            Shift(false);At=LastTime;
            Phase=2;Photo(TEXT("LatchDirect"),DoorAim());return true;
        }
        if(Phase==2)
        {
            Face(DoorAim());
            if(CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("latch-shift-release"));
            if(!CFInputQA::Press(Hero,EKeys::Insert) || !Hero->Feedback.Contains(TEXT("直接替换")) ||
                Hero->Inventory->Count(Material)!=12 || !CFInputQA::Press(Hero,EKeys::Insert) ||
                !Hero->Feedback.Contains(TEXT("木门已装好")) || !BindNorth())return Finish(false,TEXT("latch-replace"));
            Fitted=true;
            if(!Ledger() || Site->DoorState!=1 || !StockReady() || Hero->Inventory->Count(Material)!=4)
                return Finish(false,TEXT("latch-refund"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_FIT PASS direct=1 same=1 paid=12 refund=4 bag=4 roof=1 pillars=2 west=1 north=1"));
            Phase=3;Photo(TEXT("LatchFitted"),DoorAim());return true;
        }
        if(Phase==3)
        {
            if(!CFInputQA::Press(Hero,EKeys::B))return Finish(false,TEXT("latch-leave-build"));
            Face(BenchAim());
            StandStamina=Pet->Stamina;
            if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::E) || !OrderedInside())
                return Finish(false,TEXT("latch-send"));
            Phase=4;At=LastTime;return true;
        }
        if(!OrderedInside())return Finish(false,TEXT("latch-work-through-wall"));
        if(LastTime-At<10)return true;
        if(!Sealed())
        {
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_PATH status=%s"),*Craft->CraftStatus());
            return Finish(false,TEXT("latch-seal"));
        }
        if(Photo(TEXT("LatchStranded"),BenchAim()))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_HOLD PASS both=1 blocked=1 stock=2 work=0 farmer=1 stamina=1 seconds=%.3f"),LastTime-At);
        return SaveChapter(TEXT("PatioDoorHeld"),TEXT("latch-held"));
    }

    bool Refused=false,Crossed=false;

    bool OpenForWorker()
    {
        if(!StockReady() || Pet->Activity!=ECreatureActivity::Work || Pet->WorkSite!=Craft.Get() ||
            Pet->bResumeWorkAfterRest || West->DoorState!=1 || Hero->Inventory->Count(Material)!=4 ||
            Craft->CraftWork<OldProgress || LastTime-At>28)return Finish(false,TEXT("latch-open-ledger"));
        OldProgress=Craft->CraftWork;
        if(Phase==-1)
        {
            if(!OrderedInside())return Finish(false,TEXT("latch-cold-work"));
            if(LastTime-At<3)return true;
            if(!Sealed())return Finish(false,TEXT("latch-cold-route"));
            Face(DoorAim());
            if(AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) || Site->DoorState!=2 ||
                !DoorShape(true))return Finish(false,TEXT("latch-unlock"));
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_UNLOCK PASS same=1 work=0 stock=2 west=1 north=2"));
            Phase=0;At=LastTime;NorthWorker=LastP;return true;
        }
        if(Site->DoorState!=2)return Finish(false,TEXT("latch-door-drift"));
        if(!Crossed && NorthWorker.Y< -200 && LastP.Y>=-200)
        {
            const double X=NorthWorker.X+(LastP.X-NorthWorker.X)*(-200-NorthWorker.Y)/(LastP.Y-NorthWorker.Y);
            if(FMath::Abs(X)>110-Pet->GetCapsuleComponent()->GetScaledCapsuleRadius())
                return Finish(false,TEXT("latch-bypass"));
            Crossed=true;
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_CROSS PASS y=-200 x=%.3f walked=%.1f"),X,PetTravel);
        }
        NorthWorker=LastP;
        if(Crossed && !Refused && LastP.Y> -165)
        {
            Face(DoorAim());
            if(!CheckNorthRoute(true) || AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Site->DoorState!=2 || !Hero->Feedback.Contains(TEXT("伙伴还在门边")) || !DoorShape(true))
                return Finish(false,TEXT("latch-close-on-worker"));
            Refused=true;
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_SAFE PASS refused=1 worker=1 north=2 work=0 at=%s"),*LastP.ToString());
            Photo(TEXT("LatchPassing"),FVector(0,-165,85));
            return true;
        }
        if(!Craft->CraftWork)return true;
        if(!Crossed || !Refused || Pet->GetDistanceTo(Craft.Get())>220 || Pet->Stamina>=StandStamina ||
            Craft->CraftStatus().Contains(TEXT("伙伴暂时到不了")))return Finish(false,TEXT("latch-phantom"));
        if(Craft->CraftWork<2)return true;
        if(Photo(TEXT("LatchWorking"),BenchAim()))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_WORK PASS stock=2 XP=34 work=%.5f walked=%.1f at=%s"),Craft->CraftWork,PetTravel,*LastP.ToString());
        return SaveChapter(TEXT("PatioDoorWorking"),TEXT("latch-work"));
    }

    bool Revoke()
    {
        if(Phase==-1)
        {
            if(!OrderedInside())return Finish(false,TEXT("latch-cancel-cold"));
            if(LastTime-At<3)return true;
            Face(BenchAim());
            if(!Sealed() || Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::C) ||
                !CFInputQA::ShiftPress(Hero,EKeys::Enter) || !CFInputQA::Press(Hero,EKeys::C) ||
                Hero->IsBackpackOpen() || !Hero->Feedback.Contains(TEXT("已取消加工委托")))
                return Finish(false,TEXT("latch-cancel-input"));
            Phase=0;Photo(TEXT("LatchRevoked"),BenchAim());return true;
        }
        if(!Craft->CraftRecipeId.IsNone() || Craft->bCraftUsesLocalStock || Craft->CraftWork!=0 ||
            Craft->CraftInventory->Count(Material)!=2 || Craft->CraftInventory->Count(Food) ||
            Pet->Activity!=ECreatureActivity::Rest || Pet->bResumeWorkAfterRest || Pet->WorkSite!=Craft.Get() ||
            Craft->CraftStatus().Contains(TEXT("伙伴暂时到不了")))return Finish(false,TEXT("latch-restarted"));
        if(!Phase)
        {
            Face(DoorAim());
            if(AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) || Site->DoorState!=2)
                return Finish(false,TEXT("latch-cancel-door"));
            Phase=1;At=LastTime;return true;
        }
        if(LastTime-At<12)return true;
        if(Pet->GetDistanceTo(Craft.Get())>220 || !CheckNorthRoute(true) || Site->DoorState!=2 || Pet->Experience!=34)
            return Finish(false,TEXT("latch-cancel-rest"));
        if(Photo(TEXT("LatchStillOff"),BenchAim()))return true;
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_CANCEL PASS rest=1 table=2 food=0 work=0 XP=34 north=2 seconds=%.2f"),LastTime-At);
        return SaveChapter(TEXT("PatioDoorOff"),TEXT("latch-off"));
    }

    bool FinalMeal()const
    {
        return Craft->CraftRecipeId.IsNone() && !Craft->bCraftUsesLocalStock && Craft->CraftWork==0 &&
            Craft->CraftInventory->Count(Material)==0 && Craft->CraftInventory->Count(Food)==1 && Pet->Experience==35 &&
            Pet->Activity==ECreatureActivity::Rest && Pet->WorkSite==Craft.Get() && !Pet->bResumeWorkAfterRest;
    }

    bool CompleteOrder()
    {
        if(LastTime-At>36 || Hero->Inventory->Count(Material)!=4 || West->DoorState!=1)
            return Finish(false,TEXT("latch-finish-clock"));
        if(!Finished)
        {
            if(!Craft->CraftRecipeId.IsNone())
            {
                if(!StockReady() || Craft->CraftWork<OldProgress || Site->DoorState!=2 || Pet->WorkSite!=Craft.Get() ||
                    Pet->Activity!=ECreatureActivity::Work || Pet->GetDistanceTo(Craft.Get())>220)
                    return Finish(false,TEXT("latch-progress"));
                OldProgress=Craft->CraftWork;
                return true;
            }
            if(!FinalMeal() || OldProgress<7 || Pet->Stamina>=StandStamina)return Finish(false,TEXT("latch-payment"));
            Finished=true;
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_PRODUCT PASS spent=2 food=1 XP=35 progress=%.4f"),OldProgress);
            Phase=0;Photo(TEXT("LatchMeal"),BenchAim());return true;
        }
        if(!FinalMeal())return Finish(false,TEXT("latch-double"));
        if(Phase==0)return Plan(FVector(0,-100,60),1) || Finish(false,TEXT("latch-stand"));
        if(Phase==2)return Plan(FVector(0,-430,60),3) || Finish(false,TEXT("latch-enter"));
        if(Phase==1 || Phase==3)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("latch-player-walk"));}
            if(!R)return true;
            if(Phase==1)
            {
                Face(FVector(0,-200,245));
                if(!CheckNorthRoute(true) || AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                    Site->DoorState!=2 || !Hero->Feedback.Contains(TEXT("你挡住了门扇")))
                    return Finish(false,TEXT("latch-self"));
                UE_LOG(LogTemp,Display,TEXT("CF_LATCH_SELF PASS blocked=1 north=2"));
                Phase=2;Photo(TEXT("LatchStepBack"),FVector(0,-200,245));return true;
            }
            Face(FVector(0,-200,245));
            if(LastH.Y> -350 || AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Site->DoorState!=1 || !DoorShape(false))return Finish(false,TEXT("latch-close-clear"));
            Phase=4;At=LastTime;Photo(TEXT("LatchClosed"),FVector(0,-200,100));return true;
        }
        if(LastTime-At<4)return true;
        if(Site->DoorState!=1 || !FinalMeal() || !Ledger())return Finish(false,TEXT("latch-end"));
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_DONE PASS inside=1 north=1 west=1 food=1 XP=35 bag=4"));
        return SaveChapter(TEXT("PatioDoorDone"),TEXT("latch-done"));
    }

    bool ClaimMeal()
    {
        if(Craft->CraftWork || !Craft->CraftRecipeId.IsNone() || Pet->Activity!=ECreatureActivity::Rest ||
            Pet->WorkSite!=Craft.Get() || Pet->Experience!=35 || West->DoorState!=1 || Hero->Inventory->Count(Material)!=4 ||
            LastTime-At>32)return Finish(false,TEXT("latch-collect-ledger"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(FVector(0,-200,100));
            if(!FinalMeal() || LastH.Y> -350 || Site->DoorState!=1 || AHomeModule::TraceDoor(Hero)!=Site.Get() ||
                !CFInputQA::Press(Hero,EKeys::E) || Site->DoorState!=2)return Finish(false,TEXT("latch-collect-cold"));
            At=LastTime;Phase=0;return true;
        }
        if(!Phase)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(true) || !Plan(FVector(0,-90,60),1))return Finish(false,TEXT("latch-collect-out"));
            return true;
        }
        if(Phase==1 || Phase==2)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("latch-collect-walk"));}
            if(!R)return true;
            if(Phase==1)return Plan(FVector(-192,-95,60),2) || Finish(false,TEXT("latch-collect-path"));
            Face(BenchAim());
            if(Hero->TraceFacility()!=Craft.Get() || !FinalMeal() || !Craft->CraftStatus().Contains(TEXT("台内食物 1")))
                return Finish(false,TEXT("latch-collect-view"));
            Phase=3;Photo(TEXT("LatchReady"),BenchAim());return true;
        }
        if(Phase==3)
        {
            if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetWorkshop()!=Craft.Get())
                return Finish(false,TEXT("latch-collect-stock"));
            for(int32 I=0;I<int32(Food);++I)
                if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("latch-item"));
            if(Hero->Storage->GetSelection()!=int32(Food) || !CFInputQA::Press(Hero,EKeys::BackSpace) ||
                Hero->Inventory->Count(Food)!=1 || Craft->CraftInventory->Count(Food)!=0 ||
                !CFInputQA::Press(Hero,EKeys::BackSpace) || !Hero->Feedback.Contains(TEXT("仓储未改变")) ||
                Hero->Inventory->Count(Food)!=1 || Craft->CraftInventory->Count(Food)!=0)
                return Finish(false,TEXT("latch-stock-once"));
            Phase=4;Photo(TEXT("LatchOnce"),BenchAim());return true;
        }
        if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || Craft->CraftStatus().Contains(TEXT("台内食物")) ||
            Hero->Inventory->Count(Food)!=1 || Craft->CraftInventory->Count(Food)!=0 || !Ledger())
            return Finish(false,TEXT("latch-stock-close"));
        UE_LOG(LogTemp,Display,TEXT("CF_LATCH_CLAIM PASS cold=1 bag=1 table=0 twice=0 XP=35"));
        return SaveChapter(TEXT("PatioDoorTaken"),TEXT("latch-taken"));
    }

    bool TickLatch()
    {
        if(!CheckMovement())return false;
        if(!Ledger())return Finish(false,TEXT("latch-ledger"));
        if(LastTime>=NextLog)
        {
            NextLog=LastTime+2;
            UE_LOG(LogTemp,Display,TEXT("CF_LATCH_TRACE phase=%d stage=%d state=%d at=%s worker=%s bench=%s work=%.4f bag=%d stock=%d stamina=%.3f"),
                Phase,int32(Stage),int32(Pet->Activity),*LastH.ToString(),*LastP.ToString(),*Craft->GetActorLocation().ToString(),
                Craft->CraftWork,Hero->Inventory->Count(Material),Craft->CraftInventory->Count(Material),Pet->Stamina);
        }
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Stage==EStage::Wood)return GatherWood();
        if(Stage==EStage::Move)return ShiftTable();
        if(Stage==EStage::Fit)return FitLeaf();
        if(Stage==EStage::Open)return OpenForWorker();
        if(Stage==EStage::Cancel)return Revoke();
        if(Stage==EStage::Finish)return CompleteOrder();
        if(Stage==EStage::Take)return ClaimMeal();
        return Finish(false,TEXT("latch-mode"));
    }
};
