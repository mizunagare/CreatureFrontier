// 原侧院第十七段起，只操作角色按键。原屋北墙外为制作台，墙内为箱子和食槽。
struct FPatioPassage : FPickupChecks
{
    enum class EPath {PlanWall,Cancel,Stock,Complete,Meal};
    EPath Path=EPath::PlanWall;
    bool MadeFood=false,PlacedFood=false,AteFood=false,FarmerMeal=false;
    FVector PreviousGrower=FVector::ZeroVector;
    double FarmerWalk=0;
    FVector WallAim()const{return FVector(-105,-200,172);}
    float OldProgress=0;
    double NextLog=0;
    FGuid TroughId,PostId;

    bool BindNorth()
    {
        Site.Reset();
        for(TActorIterator<AHomeModule> It(World);It;++It)
            if(!It->bPreview && !It->bStaged && It->PersistentId==NorthRecord.Id)Site=*It;
        return Site.IsValid() && BindSupply();
    }

    bool Opened()const{return !Site->bUnderConstruction && Site->GetKind()==EHomeModuleKind::Doorway;}

    bool CheckWalls()const
    {
        auto Layout=HomeLayout::Collect(World);
        FString Why;
        if(!HomeLayout::Validate(Layout,Why))return false;
        if(Layout.RemoveAll([this](const auto& R){return R.Id==NorthRecord.Id;})!=1 || !HouseMatches(Layout,0))return false;
        if(Site->FloorId!=NorthRecord.FloorId || !Site->GetActorTransform().Equals(NorthRecord.Transform,.01) ||
            Site->PersistentId!=NorthRecord.Id || !Site->PaidExtraItems.IsEmpty() || Site->DoorState ||
            Site->PaidMaterials!=(Opened()?8:6))return false;
        if(Site->bUnderConstruction)
            return Site->GetKind()==EHomeModuleKind::Doorway && Site->ConstructionOriginalDefinition &&
                Site->ConstructionOriginalDefinition->Kind==EHomeModuleKind::Wall && Site->Definition->MaterialCost==8;
        return !Site->ConstructionOriginalDefinition && !Site->ConstructionCrateId.IsValid() && !Site->ConstructionSourceKind &&
            Site->ConstructionWork==0 && !Site->StorageInventory->Count(Material) &&
            (Opened() || Site->GetKind()==EHomeModuleKind::Wall);
    }

    // 单独取墙体与屋顶的碰撞，不把角色临时站位当成构件。通行另由真实按键完成。
    bool DoorShape(bool Open) const
    {
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NorthShape),false);
        for(TActorIterator<ACharacter> It(World);It;++It)Q.AddIgnoredActor(*It);
        const auto Hit=[this,&Q](const FVector& From,const FVector& To)
        {
            FHitResult H;
            World->LineTraceSingleByChannel(H,From,To,ECC_Pawn,Q);
            return H.GetActor();
        };
        const auto Across=[&Hit](double X,double Z){return Hit(FVector(X,-138,Z),FVector(X,-252,Z));};
        auto* Roof=Cast<AHomeModule>(Hit(FVector(0,-400,150),FVector(0,-400,360)));
        return Roof && Roof->GetKind()==EHomeModuleKind::Roof && !Roof->bUnderConstruction &&
            Across(-148,120)==Site.Get() && Across(148,120)==Site.Get() && Across(0,245)==Site.Get() &&
            Across(0,90)==(Open?nullptr:Site.Get());
    }

    bool StartPassage()
    {
        const auto* Args=FCommandLine::Get();
        if(FParse::Param(Args,TEXT("CFPassageCancel")))Path=EPath::Cancel;
        if(FParse::Param(Args,TEXT("CFPassageStock")))Path=EPath::Stock;
        if(FParse::Param(Args,TEXT("CFPassageDone")))Path=EPath::Complete;
        if(FParse::Param(Args,TEXT("CFPassageMeal")))Path=EPath::Meal;
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Grower=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;}):nullptr;
        if(!Worker || !Grower || !BindNorth() || !CheckWalls() || !DoorShape(Opened()) ||
            !Grower->Transform.GetLocation().Equals(LastFarmer,.1) || !FMath::IsNearlyEqual(Grower->Nutrition,Farmer->Nutrition) ||
            Hero->HasDeliverySelection() || !Worker->Transform.GetLocation().Equals(LastP,.1) ||
            !Source->PlayerTransform.GetLocation().Equals(LastH,.1) || !FMath::IsNearlyEqual(Pet->Stamina,Worker->Stamina) ||
            !FMath::IsNearlyEqual(Pet->Nutrition,Worker->Nutrition) || !OldBench.Equals(Connected(),.1))
            return Finish(false,TEXT("passage-bind"));
        const auto* Floor=House.FindByPredicate([](const auto& R){return R.Definition->Kind==EHomeModuleKind::Floor &&
            R.Transform.GetLocation().Equals(FVector(0,-400,-40),.01);});
        if(!Floor || Floor->Id!=Site->FloorId || !House.ContainsByPredicate([](const auto& R){return R.Transform.Equals(TargetFence(),.1) &&
            R.Definition->Kind==EHomeModuleKind::Fence && R.PaidMaterials==4;}) ||
            !House.ContainsByPredicate([](const auto& R){return R.Definition->Kind==EHomeModuleKind::Door;}) ||
            !Trough->GetActorLocation().Equals(FVector(100,-400,5),.1))return Finish(false,TEXT("passage-home"));

        TroughId=Trough->PersistentId;PostId=Post->PersistentId;
        NorthHero=LastH;NorthWorker=LastP;
        StartingXP=Pet->Experience;PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        const bool First=Path==EPath::PlanWall,Mid=Path==EPath::Complete,Built=Path==EPath::Meal;
        const bool Assigned=!First && !Built;
        OldProgress=Site->ConstructionWork;
        LastDelivery=Assigned?(Mid?8:4):0;
        if(Site->bUnderConstruction!=Assigned || Opened()!=Built || NorthRecord.bUnderConstruction!=Assigned ||
            NorthRecord.Definition.Get()!=Site->Definition || NorthRecord.ConstructionOriginalDefinition.Get()!=Site->ConstructionOriginalDefinition ||
            NorthRecord.PaidMaterials!=Site->PaidMaterials ||
            Hero->Inventory->Count(Material)!=(Built?3:0) || InitialFood || Hero->Inventory->Count(Fiber) || Hero->Inventory->Count(Seeds) ||
            Trough->StoredFood || Pet->Cargo->Count() || StartingXP!=Worker->Experience || StartingXP<33 || StartingXP>35 ||
            (First?(Pet->WorkSite!=Craft.Get() || Pet->Activity!=ECreatureActivity::Rest || Pet->bResumeWorkAfterRest):Pet->WorkSite!=nullptr) ||
            (Built && Pet->Activity!=ECreatureActivity::Follow) || (Assigned && Pet->Activity!=ECreatureActivity::Work) ||
            Worker->ConstructionModuleId!=(Assigned?NorthRecord.Id:FGuid()) || Worker->ConstructionModuleId.IsValid()!=Assigned ||
            Site->StorageInventory->Count(Material)!=LastDelivery || NorthRecord.StoredItems.FindRef(Material)!=LastDelivery ||
            Site->ConstructionCrateId!=NorthRecord.ConstructionCrateId || Site->ConstructionSourceKind!=NorthRecord.ConstructionSourceKind ||
            !FMath::IsNearlyEqual(OldProgress,NorthRecord.ConstructionWork) || (Mid?(OldProgress<2 || OldProgress>=6):OldProgress!=0) ||
            Brush->Remaining!=(Mid || Built?18:22) || Craft->CraftInventory->Count(Material)!=(First?4:0))
            return Finish(false,TEXT("passage-origin"));
        if(Assigned && (Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind))return Finish(false,TEXT("passage-worker"));
        if(Built)
        {
            // 河岸回程时谁先吃到最后一份粮由实际路径决定，不能用结果反推本顿预期。
            FarmerMeal=Farmer->Nutrition<=40;
            if(FarmerMeal==(Pet->Nutrition<=40) || Farmer->GetDistanceTo(Farm.Get())>220 ||
                Farmer->GetDistanceTo(Trough.Get())<=220 || Farmer->FeedingSite.IsValid() || Pet->FeedingSite.IsValid())
                return Finish(false,TEXT("north-supper-source"));
            PreviousGrower=LastFarmer;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_HUNGRY PASS diner=%s id=%s worker=%.3f farmer=%.3f"),
                FarmerMeal?TEXT("farmer"):TEXT("worker"),*(FarmerMeal?FarmerId:PetId).ToString(),Pet->Nutrition,Farmer->Nutrition);
        }
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_SOURCE PASS branch=%d id=%s floor=%s table=%d stored=%d work=%.3f hero=%s pet=%s stamina=%.2f nutrition=%.2f farmer=%.2f box=%s"),
            int32(Path),*Site->PersistentId.ToString(),*Site->FloorId.ToString(),Craft->CraftInventory->Count(Material),LastDelivery,OldProgress,
            *LastH.ToString(),*LastP.ToString(),Pet->Stamina,Pet->Nutrition,Farmer->Nutrition,*Crate->GetActorLocation().ToString());
        return true;
    }

    bool GateLedger()
    {
        if(!Site.IsValid() || !Reed.IsValid() || !Supply.IsValid() || !Post.IsValid() || !Trough.IsValid() ||
            Trough->PersistentId!=TroughId || Post->PersistentId!=PostId || !CheckPatio() || !CheckWalls() ||
            Farmer->Experience!=50 || Farm->Crop->IsOccupied() || Farm->StoredFood || Farmer->CarriedFood ||
            Farmer->Cargo->Count() || Farmer->CarriedSeeds || Pet->CarriedFood || Pet->CarriedSeeds ||
            Pet->GetCraftReturnPost() || Pet->Cargo->HasOrder() || Pet->GetFieldResource() ||
            Pet->Experience!=StartingXP || Crate->StorageInventory->Count(Material) || Supply->Remaining!=4 ||
            Reed->Remaining!=5 || !Craft->GetActorTransform().Equals(Connected(),.1) || !Craft->CraftRecipeId.IsNone() ||
            Craft->CraftWork || Craft->CraftInventory->Count(Food) || Craft->CraftInventory->Count(Fiber) ||
            Craft->CraftInventory->Count(Seeds) || Hero->Inventory->Count(Fiber) || Hero->Inventory->Count(Seeds))return false;
        const int32 Held=Pet->CargoInventory->Count(Material),CutWood=22-Brush->Remaining;
        const int32 Free=Hero->Inventory->Count(Material)+Craft->CraftInventory->Count(Material)+Held;
        const int32 Used=Site->StorageInventory->Count(Material)+(Opened()?8:0);
        if(CutWood<0 || CutWood>4 || Held!=Pet->Cargo->Count() || Held>3 ||
            Free+Used+2*int32(MadeFood)!=4+CutWood+(Opened()?3:0) ||
            Hero->Inventory->Count(Food)!=int32(MadeFood)-int32(PlacedFood) ||
            Trough->StoredFood!=int32(PlacedFood)-int32(AteFood))return false;
        for(const auto& Stack:Bag)
            if(Stack.Key!=Material && Stack.Key!=Food && Hero->Inventory->Count(Stack.Key)!=Stack.Value)return false;
        return true;
    }

    bool GateTransfers()
    {
        const int32 Load=Pet->Cargo->Count(),Paid=Site->StorageInventory->Count(Material);
        if(Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || !Site->bUnderConstruction ||
            Pet->WorkSite || Paid<LastDelivery || Site->ConstructionWork<OldProgress ||
            (Site->ConstructionWork>0 && Paid!=8))return false;
        if(Load>LastCarry)
        {
            if(LastCarry || Loads>=2 || Load!=(Loads?1:3) || Paid!=LastDelivery ||
                Pet->GetDistanceTo(Craft.Get())>221 || Craft->CraftInventory->Count(Material)!=(Loads?0:1))return false;
            ++Loads;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_CARRY PASS held=%d table=%d paid=%d distance=%.1f"),
                Load,Craft->CraftInventory->Count(Material),Paid,Pet->GetDistanceTo(Craft.Get()));
        }
        if(Paid!=LastDelivery || Load<LastCarry)
        {
            if(!LastCarry || Load || Paid!=LastDelivery+LastCarry || Pet->GetDistanceTo(Site.Get())>221)return false;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_DROP PASS held=0 paid=%d distance=%.1f"),Paid,Pet->GetDistanceTo(Site.Get()));
        }
        LastDelivery=Paid;LastCarry=Load;OldProgress=Site->ConstructionWork;
        return true;
    }

    bool SelectFrame()
    {
        Face(WallAim());
        if(!CFInputQA::Press(Hero,EKeys::B) || !CFInputQA::Press(Hero,EKeys::Eight))return false;
        for(int32 I=0;Hero->HomeBuilding->Selected!=EHomeModuleKind::Doorway && I<int32(EHomeModuleKind::Count);++I)
            if(!CFInputQA::Press(Hero,EKeys::V))return false;
        if(Hero->HomeBuilding->Selected!=EHomeModuleKind::Doorway)return false;
        Shift(true);
        At=LastTime;
        return true;
    }

    bool StartWall()
    {
        const auto Aim=WallAim();
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(false))return Finish(false,TEXT("north-path-sealed"));
            if(!ChooseWorker())return Finish(false,TEXT("north-choose"));
            Face(TableAim());
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) || Hero->GetConstructionSupply()!=Craft.Get() ||
                !Hero->GetDeliverySelectionStatus().Contains(TEXT("可用4 | 委托留0")))return Finish(false,TEXT("north-select"));
            if(!SelectFrame())return Finish(false,TEXT("north-part"));
            Phase=0;
            return true;
        }

        if(Phase==0 || Phase==1)
        {
            Face(Aim);
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("north-shift"));
            if(LastTime-At>4 || !CFInputQA::Press(Hero,EKeys::Insert))return Finish(false,TEXT("north-key"));
            if(Phase==0)
            {
                if(Site->bUnderConstruction || !Hero->Feedback.Contains(TEXT("完工退料3份")) ||
                    !Hero->Feedback.Contains(TEXT("需8份材料")) || !DoorShape(false))return Finish(false,TEXT("north-price"));
                Phase=1;Photo(TEXT("GatePrice"),Aim);
                return true;
            }
            Shift(false);
            if(!Hero->Feedback.Contains(TEXT("料源已选")) || !CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive() || !Site->bUnderConstruction ||
                Site->ConstructionCrateId.IsValid() || !DoorShape(false) || Site->StorageInventory->Count(Material) ||
                Hero->Inventory->Count(Material) || Craft->CraftInventory->Count(Material)!=4 ||
                !Site->ConstructionStatus(Hero).Contains(TEXT("所选台还差4份材料")))return Finish(false,TEXT("north-plan"));
            Phase=2;Photo(TEXT("GatePlan"),Aim);
            return true;
        }
        if(Phase==2)
        {
            Face(Aim);
            if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                AHomeModule::TraceConstruction(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                !GateTransfers())return Finish(false,TEXT("north-dispatch"));
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_PLAN PASS table=4 spent=0 old=6 new=8 blocked=1 single=1"));
            Phase=3;At=LastTime;
            return true;
        }
        if(!GateTransfers() || LastTime-At>45 || OldProgress || LastDelivery>4)return Finish(false,TEXT("north-transport"));
        if(LastDelivery!=4)return true;

        if(Phase==3)
        {
            StandStamina=Pet->Stamina;
            At=LastTime;Phase=4;Photo(TEXT("GateWait"),Aim);
            return true;
        }
        if(LastTime-At<3 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(Loads!=2 || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina,.01f) || !CheckNorthRoute(false) ||
            !Site->ConstructionStatus(Hero).Contains(TEXT("缺料等待")) ||
            !FConstructionSupply::Inspect(Craft.Get()).WorkshopHint().EndsWith(TEXT("需补4")) ||
            !Hero->SaveProgress(TEXT("PatioHalfGate")))return Finish(false,TEXT("north-pause"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_WAIT PASS paid=4 table=0 missing=4 work=0 refund=0 blocked=1 trips=2 stamina=%.2f walk=%.1f"),
            Pet->Stamina,PetTravel);
        return Finish(true,TEXT("north-half"));
    }

    bool RestoreNorth(const TCHAR* Slot)
    {
        const auto Stamina=Pet->Stamina,Nutrition=Pet->Nutrition;
        const float GrowerNutrition=Farmer->Nutrition;
        const int32 Wood=Hero->Inventory->Count(Material),Held=Pet->Cargo->Count();
        const float Work=Site->ConstructionWork;
        if(!Hero->SaveProgress(Slot) || !Hero->LoadProgress(Slot) || !Bind() || !BindNorth() ||
            !Hero->GetActorLocation().Equals(LastH,.1) || !Pet->GetActorLocation().Equals(LastP,.1) ||
            !Farmer->GetActorLocation().Equals(LastFarmer,.1) || !FMath::IsNearlyEqual(GrowerNutrition,Farmer->Nutrition) ||
            !FMath::IsNearlyEqual(Stamina,Pet->Stamina) ||
            !FMath::IsNearlyEqual(Nutrition,Pet->Nutrition) || Hero->Inventory->Count(Material)!=Wood || Pet->Cargo->Count()!=Held ||
            !FMath::IsNearlyEqual(Work,Site->ConstructionWork))return false;
        return GateLedger() && DoorShape(Opened()) && !Pet->Construction->GetSite();
    }

    bool UndoNorth()
    {
        if(Phase==-1)
        {
            if(LastTime-At<1)return true;
            Face(WallAim());
            if(!GateTransfers() || AHomeModule::TraceConstruction(Hero)!=Site.Get() ||
                !CFInputQA::Press(Hero,EKeys::X) || !Hero->Feedback.Contains(TEXT("已取消改建并恢复原墙")) ||
                !Hero->Feedback.Contains(TEXT("已退回4份材料")) || Pet->Construction->GetSite() ||
                Pet->Activity!=ECreatureActivity::Follow || Pet->bResumeWorkAfterRest ||
                Hero->Inventory->Count(Material)!=4 || Site->bUnderConstruction || Site->GetKind()!=EHomeModuleKind::Wall ||
                !DoorShape(false) || !GateLedger())return Finish(false,TEXT("north-undo"));
            Phase=0;At=LastTime;Photo(TEXT("GateCancelled"),WallAim());
            return true;
        }
        if(Phase==0)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!SelectFrame())return Finish(false,TEXT("north-again-select"));
            Phase=1;return true;
        }
        if(Phase==1 || Phase==2)
        {
            Face(WallAim());
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift))
                return LastTime-At<1 || Finish(false,TEXT("north-again-modifier"));
            if(LastTime-At>4 || !CFInputQA::Press(Hero,EKeys::Insert))return Finish(false,TEXT("north-again-confirm"));
            if(Phase==1)
            {
                if(Site->bUnderConstruction || !Hero->Feedback.Contains(TEXT("完工退料3份")))return Finish(false,TEXT("north-again-price"));
                Phase=2;return true;
            }
            Shift(false);
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_REPLAN state=%d keys=%d wood=%d feedback=%s"),int32(Site->bUnderConstruction),
                Site->StorageInventory->GetStacks().Num(),Site->StorageInventory->Count(Material),*Hero->Feedback);
            if(!Site->bUnderConstruction || !Hero->Feedback.Contains(TEXT("V选料源")) || Site->ConstructionCrateId.IsValid() || Site->StorageInventory->Count(Material) ||
                Hero->Inventory->Count(Material)!=4 || !DoorShape(false) || !GateLedger() ||
                !CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive())return Finish(false,TEXT("north-again-plan"));
            Phase=3;Photo(TEXT("GateReplanned"),WallAim());return true;
        }
        if(Phase==3)
        {
            Face(WallAim());
            if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::X) ||
                Site->bUnderConstruction || Site->GetKind()!=EHomeModuleKind::Wall || !DoorShape(false) ||
                Hero->Inventory->Count(Material)!=4 || !Hero->Feedback.Contains(TEXT("已退回0份材料")) ||
                !GateLedger())return Finish(false,TEXT("north-again-cancel"));
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_REPLAN PASS noLoad=1 empty=1 refund=0 bag=4"));
            Phase=4;At=LastTime;
            return true;
        }
        if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(!CheckNorthRoute(false) || !RestoreNorth(TEXT("PatioWallBack")) || Hero->Inventory->Count(Material)!=4 || Site->PaidMaterials!=6 ||
            Site->GetKind()!=EHomeModuleKind::Wall || Pet->Activity!=ECreatureActivity::Follow)
            return Finish(false,TEXT("north-undo-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_UNDO PASS refund=4 paid=6 idle=1 wall=1 blocked=1 restored=1"));
        return Finish(true,TEXT("north-restored"));
    }

    bool StockNorth()
    {
        if(!GateTransfers() || LastTime-At>75)return Finish(false,TEXT("north-hauler"));
        if(Phase==-1)
        {
            if(LastTime-At<1.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Site->ConstructionWork || !CheckNorthRoute(false))return Finish(false,TEXT("north-wait-wall"));
            StandStamina=Pet->Stamina;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_RESUME PASS worker=1 stored=4 table=0 blocked=1"));
            return Plan(FVector(-700,540,40),0) || Finish(false,TEXT("north-brush-bend"));
        }
        if(Phase!=6 && (!FMath::IsNearlyEqual(StandStamina,Pet->Stamina,.01f) || Site->ConstructionWork ||
            LastDelivery!=4 || Pet->Activity!=ECreatureActivity::Work))return Finish(false,TEXT("north-no-stock"));
        if(Phase==0 || Phase==1 || Phase==3 || Phase==4)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("north-walk-brush"));}
            if(!R)return true;
            if(Phase==0)return Plan(Brush->GetActorLocation()+FVector(160,150,40),1) || Finish(false,TEXT("north-brush-plan"));
            if(Phase==1)
            {
                Face(Brush->GetActorLocation());
                if(Hero->TraceResource()!=Brush.Get() || !Brush->CanReach(Hero,300) || !CFInputQA::Press(Hero,EKeys::M) ||
                    !Hero->Gathering->IsGathering() || Hero->Inventory->Count(Material)!=1 || Brush->Remaining!=21)
                    return Finish(false,TEXT("north-gather"));
                Phase=2;return true;
            }
            if(Phase==3)return Plan(FVector(-247,10,40),4) || Finish(false,TEXT("north-stock-target"));
            Face(TableAim());
            if(Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())>300 || !CFInputQA::Press(Hero,EKeys::C) ||
                !Hero->IsBackpackOpen() || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetWorkshop()!=Craft.Get() ||
                Hero->Storage->GetSelection()!=int32(Material) || Hero->Inventory->Count(Material)!=4 ||
                !FConstructionSupply::Inspect(Craft.Get()).WorkshopHint().EndsWith(TEXT("需补4")))return Finish(false,TEXT("north-inventory"));
            Phase=5;Photo(TEXT("GateNeed"),TableAim());return true;
        }
        if(Phase==2)
        {
            Face(Brush->GetActorLocation());
            if(!Hero->Gathering->IsGathering())return Finish(false,TEXT("north-hold"));
            if(Hero->Inventory->Count(Material)<4)return true;
            if(!CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Material)!=4 ||
                Brush->Remaining!=18 || HeroTravel<650)return Finish(false,TEXT("north-wood"));
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_BRUSH PASS brush=18 bag=4 paid=4 work=0 travel=%.1f"),HeroTravel);
            Phase=7;Photo(TEXT("GateBrush"),Brush->GetActorLocation());return true;
        }
        if(Phase==7)return Plan(FVector(-695,10,40),3) || Finish(false,TEXT("north-stock-bend"));
        if(Phase==5)
        {
            if(Hero->Storage->GetWorkshop()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::Right) ||
                Hero->Inventory->Count(Material) || Craft->CraftInventory->Count(Material)!=4 || !GateLedger() ||
                !FConstructionSupply::Inspect(Craft.Get()).WorkshopHint().EndsWith(TEXT("待交料")))
                return Finish(false,TEXT("north-deposit"));
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_STOCK PASS table=4 paid=4 bag=0 original=1"));
            if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return Finish(false,TEXT("north-close"));
            Phase=6;At=LastTime;
            return true;
        }
        if(Phase!=6)return Finish(false,TEXT("north-phase"));
        if(LastDelivery==8 && Site->ConstructionWork>.6f && Photo(TEXT("GateWork"),WallAim()))return true;
        if(LastDelivery!=8 || Site->ConstructionWork<2)return true;
        if(Loads!=2 || LastCarry || HeroTravel<1300 || !DoorShape(false) || Site->ConstructionWork>=5 ||
            !Hero->SaveProgress(TEXT("PatioGateWork")))return Finish(false,TEXT("north-mid"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_MID PASS paid=8 table=0 bag=0 blocked=1 trips=2 work=%.3f travel=%.1f"),Site->ConstructionWork,HeroTravel);
        return Finish(true,TEXT("north-ready"));
    }

    bool CompleteNorth()
    {
        if(LastTime-At>40)return Finish(false,TEXT("north-finish-time"));
        if(Site->bUnderConstruction)
        {
            if(!GateTransfers() || !DoorShape(false) || LastDelivery!=8 || Hero->Inventory->Count(Material))
                return Finish(false,TEXT("north-building"));
            if(Phase==-1)
            {
                Phase=0;
                UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_BUILD PASS sameWall=1 stored=8 progress=%.3f worker=1"),OldProgress);
                Photo(TEXT("GateResumed"),WallAim());
            }
            return true;
        }
        if(!Opened() || OldProgress<5.5f || Site->PaidMaterials!=8 || Hero->Inventory->Count(Material)!=3 ||
            Craft->CraftInventory->Count(Material) || Pet->Construction->GetSite() || Pet->Cargo->Count() ||
            Pet->Activity!=ECreatureActivity::Follow || !DoorShape(true))return Finish(false,TEXT("north-settlement"));
        if(Phase==0)
        {
            if(!Hero->Feedback.Contains(TEXT("旧墙退料3份，已放入背包")))return Finish(false,TEXT("north-feedback"));
            Photo(TEXT("GateRefund"),FVector(0,-200,90));
            Phase=1;At=LastTime;return true;
        }
        if(LastTime-At<1.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(!CheckNorthRoute(true))return Finish(false,TEXT("north-path-open"));
        if(!RestoreNorth(TEXT("PatioOpened")) || !Opened() || Hero->Inventory->Count(Material)!=3 ||
            Pet->Activity!=ECreatureActivity::Follow || Site->PaidMaterials!=8)return Finish(false,TEXT("north-read"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_FINISH PASS paid=8 refund=3 frame=1 roof=1 pillars=2 empty=1 restored=1 id=%s"),*Site->PersistentId.ToString());
        return Finish(true,TEXT("north-open"));
    }

    bool PlayerIn=false,WorkerIn=false;
    FVector NorthHero,NorthWorker;

    bool WatchMeal()
    {
        if(!Trough.IsValid() || !Opened() || Pet->Activity!=ECreatureActivity::Follow ||
            Hero->GetActorLocation().Y< -600)return false;
        FarmerWalk+=FVector::Dist2D(PreviousGrower,LastFarmer);
        PreviousGrower=LastFarmer;
        const auto Track=[](const FVector& Before,const FVector& Now,bool& In,const TCHAR* Who)
        {
            if(Before.Y>=-200 && Now.Y< -200 && !In)
            // 记录第一次越过北墙的实际位置，不能用抵达屋内替代穿过门框。
            {
                const double Alpha=(-200-Before.Y)/(Now.Y-Before.Y);
                const auto DoorPoint=Before+(Now-Before)*Alpha;
                if(FMath::Abs(DoorPoint.X)>110 || DoorPoint.Z<35 || DoorPoint.Z>100)return false;
                UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_CROSS PASS who=%s center=%s"),Who,*DoorPoint.ToString());
                In=true;
            }
            return true;
        };
        if(!Track(NorthHero,LastH,PlayerIn,TEXT("hero")) || !Track(NorthWorker,LastP,WorkerIn,TEXT("worker")))return false;
        NorthHero=LastH;NorthWorker=LastP;
        auto* Diner=FarmerMeal?Farmer.Get():Pet.Get();
        const float Before=FarmerMeal?PreviousFarmerNutrition:PreviousNutrition;
        if(FarmerMeal?Pet->Nutrition>PreviousNutrition+.1f:Farmer->Nutrition>PreviousFarmerNutrition+.1f)return false;
        if(Diner->Nutrition>Before+.1f)
        {
            const float Gain=Diner->Nutrition-Before;
            if(!PlacedFood || AteFood || Trough->StoredFood || Gain<34.8 || Gain>35.01 ||
                Diner->GetDistanceTo(Trough.Get())>221 || Diner->AutoFeedCooldown<=0 ||
                (FarmerMeal && (FarmerWalk<300 || Farmer->GetDistanceTo(Farm.Get())<=220)))return false;
            if(Hero->Feedback!=Diner->GetCreatureName()+TEXT("已在食槽进食，饱食 +35.0"))return false;
            AteFood=true;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_SERVED PASS stock=0 increase=%.2f from=%.2f to=%.2f distance=%.1f position=%s diner=%s id=%s"),
                Gain,Before,Diner->Nutrition,Diner->GetDistanceTo(Trough.Get()),*Diner->GetActorLocation().ToString(),
                FarmerMeal?TEXT("farmer"):TEXT("worker"),*Diner->PersistentId.ToString());
        }
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        return true;
    }

    // 实体扫掠只排除瞬时站位；后续真正行走时保持玩家、伙伴和家具之间的碰撞。
    bool CheckNorthRoute(bool Open)const
    {
        if(UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World) || !DoorShape(Open))return false;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(PassageWidth),false);
        for(TActorIterator<ACharacter> It(World);It;++It)Q.AddIgnoredActor(*It);
        for(const auto* Body:{Hero->GetCapsuleComponent(),Pet->GetCapsuleComponent()})
        {
            const auto R=Body->GetScaledCapsuleRadius(),H=Body->GetScaledCapsuleHalfHeight();
            FHitResult Hit;
            const bool Blocked=World->SweepSingleByChannel(Hit,FVector(0,-125,H-28),FVector(0,-455,H-28),
                FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(R,H),Q);
            if(Blocked==Open || (Blocked && Hit.GetActor()!=Site.Get()))return false;
        }
        // 西门仍然可用，仅核对能否找到完整路线会漏掉绕路。逐段检查跨越北墙的位置。
        auto* Walk=UNavigationSystemV1::FindPathToLocationSynchronously(World,FVector(0,-125,-30),FVector(-20,-455,-30),Hero);
        if(!Walk || !Walk->IsValid() || Walk->IsPartial() || Walk->PathPoints.Num()<2)return false;
        const auto& Points=Walk->PathPoints;
        for(int32 I=1;I<Points.Num();++I)
        {
            const auto& A=Points[I-1];
            const auto& B=Points[I];
            if(A.Y< -200 || B.Y>=-200)continue;
            const double X=A.X+(B.X-A.X)*(-200-A.Y)/(B.Y-A.Y);
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_ROUTE open=%d crossing=%.1f points=%d"),int32(Open),X,Points.Num());
            if(Open?FMath::Abs(X)>110-Hero->GetCapsuleComponent()->GetScaledCapsuleRadius():FMath::Abs(X)<200)return false;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_NAV PASS open=%d sweeps=2 full=1 direct=%d"),int32(Open),int32(Open));
            return true;
        }
        return false;
    }

    bool ThroughNorth()
    {
        if(LastTime-At>38)return Finish(false,TEXT("north-meal-time"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(TableAim());
            if(LastH.Y< -180 || LastP.Y< -180 || (FarmerMeal?Farmer->Nutrition:Pet->Nutrition)>40 || Hero->TraceFacility()!=Craft.Get() ||
                !CFInputQA::Press(Hero,EKeys::Three) || Hero->Inventory->Count(Material)!=1 || Hero->Inventory->Count(Food)!=1)
                return Finish(false,TEXT("north-cook"));
            MadeFood=true;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_FOOD PASS refund=3 spent=2 bag=1 food=1"));
            Phase=0;Photo(TEXT("GateFood"),TableAim());
            return true;
        }
        if(Phase==0)return Plan(FVector(-195,-125,60),1) || Finish(false,TEXT("north-corner-plan"));
        if(Phase>=1 && Phase<=3)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("north-door-walk"));}
            if(!R)return true;
            if(Phase==1)return Plan(FVector(0,-135,60),2) || Finish(false,TEXT("north-threshold-plan"));
            if(Phase==2 && !CheckNorthRoute(true))return Finish(false,TEXT("north-path-loaded"));
            if(Phase==2)return Plan(FVector(-20,-455,60),3) || Finish(false,TEXT("north-through-plan"));
            if(!PlayerIn || LastH.Y>=-370 || FMath::Abs(LastH.X)>130)return Finish(false,TEXT("north-inside"));
            Phase=4;
        }
        if(Phase==4)
        {
            const FVector Aim=Trough->GetActorLocation()+FVector(0,0,30);
            Face(Aim);
            if(Hero->TraceFacility()!=Trough.Get())return true;
            if(!CFInputQA::Press(Hero,EKeys::U) || Trough->StoredFood!=1 || Hero->Inventory->Count(Food))
                return Finish(false,TEXT("north-trough"));
            PlacedFood=true;
            Phase=5;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_PANTRY PASS heroInside=1 stored=1 bag=0 nutrition=%.2f"),Pet->Nutrition);
            Photo(TEXT("GatePantry"),Aim);
            return true;
        }
        // 面向屋内，在入口和食槽之间给跟随伙伴留位置。进食后观察原农工走回工位。
        if(!AteFood || !WorkerIn || LastP.Y>=-200)
        {
            Face(LastH+FVector(0,-400,50));
            return true;
        }
        if(LastH.Y>=-370)return Finish(false,TEXT("north-together"));
        if(Photo(TEXT("GateTogether"),FarmerMeal?LastFarmer:LastP))return true;
        if(Farmer->FeedingSite.IsValid() || Pet->FeedingSite.IsValid() || Farmer->GetDistanceTo(Farm.Get())>220)
        {
            Face(LastH+FVector(0,-400,50));
            return true;
        }
        if(FarmerMeal && FarmerWalk<600)return Finish(false,TEXT("north-farmer-walk"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_DUTY PASS diner=%s atFarm=1 following=1 farmWalk=%.1f farmDistance=%.1f"),
            FarmerMeal?TEXT("farmer"):TEXT("worker"),FarmerWalk,Farmer->GetDistanceTo(Farm.Get()));
        if(!PlayerIn || HeroTravel<425 || PetTravel<250 || !RestoreNorth(TEXT("PatioSupper")) ||
            Hero->Inventory->Count(Material)!=1 || Pet->Activity!=ECreatureActivity::Follow ||
            Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work || Farmer->GetDistanceTo(Farm.Get())>220)
            return Finish(false,TEXT("north-supper"));
        UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_SUPPER PASS player=1 worker=1 eaten=1 material=1 food=0 trough=0 restored=1 walk=%.1f/%.1f"),
            HeroTravel,PetTravel);
        return Finish(true,TEXT("north-supper"));
    }

    bool TickPassage()
    {
        if(!CheckMovement())return false;
        if(!Site.IsValid() || !Trough.IsValid() || !Post.IsValid() || !Supply.IsValid())return Finish(false,TEXT("north-lost"));
        if(LastTime>=NextLog)
        {
            NextLog=LastTime+2;
            UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_TRACE phase=%d saved=%d state=%d table=%d bag=%d held=%d atWall=%d paid=%d work=%.3f food=%d/%d nutrition=%.2f stamina=%.2f worker=%s"),
                Phase,int32(Path),int32(Pet->Activity),Craft->CraftInventory->Count(Material),Hero->Inventory->Count(Material),Pet->Cargo->Count(),
                Site->StorageInventory->Count(Material),Site->PaidMaterials,Site->ConstructionWork,Hero->Inventory->Count(Food),Trough->StoredFood,
                Pet->Nutrition,Pet->Stamina,*LastP.ToString());
            if(Path==EPath::Meal)UE_LOG(LogTemp,Display,TEXT("CF_PASSAGE_GROWER at=%s farm=%.1f trough=%.1f nutrition=%.2f feeding=%d walk=%.1f"),
                *LastFarmer.ToString(),Farmer->GetDistanceTo(Farm.Get()),Farmer->GetDistanceTo(Trough.Get()),Farmer->Nutrition,Farmer->FeedingSite.IsValid(),FarmerWalk);
        }
        if(Path==EPath::Meal && !WatchMeal())return Finish(false,TEXT("north-meal-ledger"));
        if(!GateLedger())return Finish(false,TEXT("north-ledger"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Path==EPath::Cancel)return UndoNorth();
        if(Path==EPath::Stock)return StockNorth();
        if(Path==EPath::Complete)return CompleteNorth();
        if(Path==EPath::Meal)return ThroughNorth();
        return StartWall();
    }
};
