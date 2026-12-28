// 接续原侧院第二茬的播种现场，不改角色、作物、设施或资源状态。
// 三段主线均用独立快捷槽，旧委托、最初的九件模块和两位伙伴须分别核对。
struct FPatioSupply : FPatioAssist
{
    bool BrushFixture=false, Weaving=false, Hauling=false, Faults=false, Ready=false, Worked=false;
    bool ReserveOrder=false,ResumeOrder=false,OrderPlaced=false,RefundCheck=false;
    bool BeginBreak=false, ColdRest=false, Reassign=false, Woke=false;
    bool Refill=false, Deposit=false, PanelClosed=false, TakeBack=false;
    float StandStamina=0;
    TWeakObjectPtr<AHomeModule> Site;
    int32 StartingXP=0,Loads=0,LastCarry=0,LastDelivery=0;
    double StartWalk=0,StillSince=-1;
    bool CrossingSaved=false, Crossing=false, BackAtFarm=false;
    FVector FarmerOrigin=FVector::ZeroVector;
    static FTransform TargetFence(){return FTransform(FRotator(0,90,0),FVector(200,0,-30));}
    static FVector TableAim(){return FVector(0,0,30);}
    static FVector SiteAim(){return FVector(200,0,60);}

    bool BindSupply()
    {
        if(!BindFoodOrder())return false;
        for(TActorIterator<AResourceNode> It(World);It;++It)
            if(It->PersistentId==FGuid(0xCF170000,0,0,8) && It->Definition && It->Definition->OutputItem==Fiber)Reed=*It;
        if(SupplySiteId.IsValid())
            for(TActorIterator<AHomeModule> It(World);It;++It)
                if(!It->bPreview && !It->bStaged && It->PersistentId==SupplySiteId)Site=*It;
        return Reed.IsValid() && (!SupplySiteId.IsValid() || Site.IsValid());
    }

    bool InitSupply()
    {
        Crossing=FParse::Param(FCommandLine::Get(),TEXT("CFPatioCrossing"));
        Reassign=FParse::Param(FCommandLine::Get(),TEXT("CFPatioReassign"));
        BeginBreak=FParse::Param(FCommandLine::Get(),TEXT("CFPatioBreak"));
        ColdRest=FParse::Param(FCommandLine::Get(),TEXT("CFPatioColdRest"));
        HandScreen=FParse::Param(FCommandLine::Get(),TEXT("CFPatioHandScreen"));
        BrushFixture=FParse::Param(FCommandLine::Get(),TEXT("CFPatioBrush"));
        Weaving=FParse::Param(FCommandLine::Get(),TEXT("CFPatioWeaving"));
        Hauling=FParse::Param(FCommandLine::Get(),TEXT("CFPatioLoad"));
        Faults=FParse::Param(FCommandLine::Get(),TEXT("CFPatioSupplyRules"));
        RefundCheck=FParse::Param(FCommandLine::Get(),TEXT("CFPatioRefund"));
        ReserveOrder=FParse::Param(FCommandLine::Get(),TEXT("CFPatioReserve"));
        ResumeOrder=FParse::Param(FCommandLine::Get(),TEXT("CFPatioSupplyWait"));
        Refill=FParse::Param(FCommandLine::Get(),TEXT("CFPatioRefill"));
        Deposit=FParse::Param(FCommandLine::Get(),TEXT("CFPatioDeposit"));
        TakeBack=FParse::Param(FCommandLine::Get(),TEXT("CFPatioTakeBack"));
        if(!BindSupply() || !OldBench.Equals(Connected(),.1) || InitialFood || Supply->Remaining!=4 ||
            Hero->Inventory->Count(Material)!=int32(Deposit) || Hero->Inventory->Count(Fiber) || Crate->StorageInventory->Count(Material) ||
            !Brush->Definition || Brush->Definition->OutputItem!=Material || Hero->HasDeliverySelection() ||
            !Post->GetActorLocation().Equals(FVector(0,-900,-15),.1))return Finish(false,TEXT("supply-origin"));
        const auto* Source=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Source?Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        if(!Worker || !Worker->Transform.GetLocation().Equals(LastP,.1) || !Source->PlayerTransform.GetLocation().Equals(LastH,.1) ||
            !FMath::IsNearlyEqual(Pet->Nutrition,Worker->Nutrition) || !FMath::IsNearlyEqual(Pet->Stamina,Worker->Stamina))
            return Finish(false,TEXT("supply-poses"));
        InitialBrush=Brush->Remaining+(Weaving || Hauling?1:0)+int32(Deposit);
        InitialReed=Reed->Remaining+(Weaving || Hauling?2:0);
        if((Refill || Deposit) && (!Hauling || !ResumeOrder || (Refill && Deposit) ||
            InitialBrush!=24 || InitialReed!=9 || !KeptOrder()))return Finish(false,TEXT("restock-source"));
        StartingXP=Pet->Experience;
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        PreviousStock=Trough->StoredFood;PreviousMeals=Pet->CarriedFood;
        PreviousHarvest=Farmer->Experience-44;
        InTransit=true;
        if(InitialBrush<2 || InitialReed<3 || Pet->CarriedSeeds || (!BrushFixture && Pet->CarriedFood) ||
            Craft->CraftInventory->Count(Material)!=(Crossing?4:Hauling || Weaving?1:0) ||
            Craft->CraftInventory->Count(Fiber)!=(Weaving?2:0))
            return Finish(false,TEXT("supply-stock"));
        if(Hauling || Weaving)
        {
            if(Farmer->Experience!=50 || Farm->Crop->IsOccupied() || Farm->StoredFood || PreviousStock>3 ||
                Worker->Experience!=StartingXP || StartingXP<(Hauling?30:29) || StartingXP>(Hauling?32:31))
                return Finish(false,TEXT("supply-harvest"));
            Eaten=3-PreviousStock;
        }
        if(Hauling)
        {
            if(!Site.IsValid() || !Site->GetActorTransform().Equals(TargetFence(),.1) || Site->FloorId!=GroundId ||
                Site->ConstructionCrateId!=CraftId || Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind ||
                Site->StorageInventory->Count(Material)!=(ResumeOrder?3:0) || Site->ConstructionWork!=0 || Pet->WorkSite ||
                Pet->Construction->GetSite()!=Site.Get() || Worker->ConstructionModuleId!=SupplySiteId ||
                Pet->Cargo->Count()!=((ResumeOrder || Crossing)?0:3) ||
                (ColdRest?(Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest):
                    (Pet->Activity!=ECreatureActivity::Work || Pet->bResumeWorkAfterRest)) ||
                (ResumeOrder?Craft->CraftRecipeId!=TEXT("WeaveSupplies"):!Craft->CraftRecipeId.IsNone()) ||
                Pet->GetCraftReturnPost())return Finish(false,TEXT("supply-carry-restore"));
            LastCarry=ResumeOrder?0:3;LastDelivery=ResumeOrder?3:0;Loads=1;Phase=ColdRest?41:ResumeOrder?23:19;
            StandStamina=Pet->Stamina;
            if(Crossing)
            {
                FarmerOrigin=LastFarmer;
                const auto* SavedFarmer=Source->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;});
                if(!SavedFarmer || !SavedFarmer->Transform.GetLocation().Equals(LastFarmer,.1) ||
                    Pet->GetDistanceTo(Farmer.Get())>80 || Farmer->GetDistanceTo(Farm.Get())<=300 ||
                    Pet->GetDistanceTo(Craft.Get())<=500 || Worker->Stamina<30 || PreviousStock!=1)
                    return Finish(false,TEXT("crossing-pose"));
                Loads=LastCarry=0;Phase=50;
                UE_LOG(LogTemp,Display,TEXT("CF_CROSSING_START PASS table=4 trough=1 worker=%s farmer=%s"),*LastP.ToString(),*LastFarmer.ToString());
            }
        }
        else if(Weaving)
        {
            WorkBefore=Craft->CraftWork;
            if(Craft->GetCraftHelper()!=Pet.Get() || Pet->WorkSite!=Craft.Get() || Pet->GetCraftReturnPost()!=Post.Get() ||
                Craft->CraftRecipeId!=TEXT("WeaveSupplies") || !Craft->bCraftUsesLocalStock ||
                WorkBefore<2 || WorkBefore>=8 || Worker->WorkSiteId!=CraftId || Pet->Cargo->Count())
                return Finish(false,TEXT("supply-weave-restore"));
            Phase=10;
        }
        else if(BrushFixture)
        {
            if(!LastH.Equals(FVector(-599.381,450.927,40.15),.2) || InitialBrush!=24 || StartingXP!=28 || Pet->WorkSite!=Post.Get() ||
                Farmer->Experience!=50 || Pet->CarriedFood!=1 || Farm->StoredFood!=1 || PreviousStock || Farm->Crop->IsOccupied())
                return Finish(false,TEXT("supply-brush-original"));
            Eaten=1;
            Phase=31;
        }
        else if(Pet->WorkSite!=Post.Get() || StartingXP!=28 || Farmer->Experience!=47 || Trough->StoredFood ||
            !Farm->Crop->bPlanted || Farm->Crop->Seeds!=2 || Farm->StoredFood || !Craft->CraftRecipeId.IsNone() ||
            Pet->Cargo->Count())return Finish(false,TEXT("supply-start"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_SOURCE PASS weave=%d carry=%d rules=%d id=%s brush=%d reed=%d xp=%d/%d work=%.3f trough=%d"),
            Weaving,Hauling,Faults,*PetId.ToString(),InitialBrush,InitialReed,StartingXP,Farmer->Experience,WorkBefore,PreviousStock);
        return true;
    }

    bool OriginalHome() const
    {
        auto Layout=HomeLayout::Collect(World);
        if(SupplySiteId.IsValid())
        {
            if(!Site.IsValid() || Site->PersistentId!=SupplySiteId || Site->GetKind()!=EHomeModuleKind::Fence ||
                Site->FloorId!=GroundId || !Site->GetActorTransform().Equals(TargetFence(),.1) ||
                Layout.RemoveAll([this](const FHomeModuleRecord& R){return R.Id==SupplySiteId;})!=1)return false;
        }
        return HouseMatches(Layout,0);
    }

    bool AuditSupply()
    {
        if(!Reed.IsValid() || !Post.IsValid() || !Trough.IsValid() || !Supply.IsValid() || !CheckPatio() ||
            !CountMeals() || !OriginalHome() || !Craft->GetActorTransform().Equals(Connected(),.1))return false;
        const int32 Harvested=Farmer->Experience-47;
        if(Harvested<0 || Harvested>3 || Farm->Crop->Seeds+int32(Farm->Crop->bPlanted)+Harvested!=3 ||
            Farm->StoredFood+Pet->CarriedFood+Trough->StoredFood+Eaten!=Harvested || Farmer->CarriedFood ||
            Farmer->CarriedSeeds || Farmer->Cargo->Count() || Pet->CarriedSeeds ||
            Hero->Inventory->Count(Food) || Craft->CraftInventory->Count(Food) || Craft->CraftInventory->Count(Seeds) ||
            Hero->Inventory->Count(Seeds) || Supply->Remaining!=4 || Crate->StorageInventory->Count(Material))return false;
        const int32 Wood=InitialBrush-Brush->Remaining, Reeds=InitialReed-Reed->Remaining;
        const int32 InPaw=Pet->CargoInventory->Count(Material);
        const int32 Total=Hero->Inventory->Count(Material)+Craft->CraftInventory->Count(Material)+InPaw+
            (Site.IsValid()?Site->StorageInventory->Count(Material)+Site->PaidMaterials:0);
        const bool Done=Hauling || (Weaving && (Craft->CraftRecipeId.IsNone() || OrderPlaced));
        if((Refill || Deposit) && (!KeptOrder() || Reeds!=2 || Wood<(Deposit?2:1)))return false;
        if(Wood<0 || Wood>((Refill || Deposit)?2:1) || Reeds<0 || Reeds>2 || Pet->Cargo->Count()!=InPaw || InPaw>3 ||
            Total!=Wood+(Done?3:0) || Hero->Inventory->Count(Fiber)+Craft->CraftInventory->Count(Fiber)+(Done?2:0)!=Reeds ||
            Pet->Experience!=StartingXP+Delivered+int32(Done && !Hauling))return false;
        for(const auto& Entry:Bag)
            if(Entry.Key!=Material && Entry.Key!=Fiber && Hero->Inventory->Count(Entry.Key)!=Entry.Value)return false;
        return true;
    }

    bool LoadWeave()
    {
        const auto* Catalog=UCraftingCatalog::Load();
        const auto* Recipe=Catalog?Catalog->Find(TEXT("WeaveSupplies")):nullptr;
        if(!Recipe || Recipe->Inputs.FindRef(Material)!=1 || Recipe->Inputs.FindRef(Fiber)!=2 ||
            Recipe->Output!=Material || Recipe->OutputAmount!=4 || !QueueTableOrder(Recipe->Id))
            return Finish(false,TEXT("weave-recipe"));
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetWorkshop()!=Craft.Get() ||
            !CFInputQA::Press(Hero,EKeys::Enter))return Finish(false,TEXT("weave-material"));
        for(int32 I=0;I<static_cast<int32>(Fiber);++I)
            if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("weave-fiber-item"));
        if(!CFInputQA::Press(Hero,EKeys::Enter) || !CFInputQA::Press(Hero,EKeys::Enter) ||
            !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || !AuditSupply() ||
            Craft->CraftInventory->Count(Material)!=1 || Craft->CraftInventory->Count(Fiber)!=2 ||
            !CFInputQA::Press(Hero,EKeys::V) || Hero->GetConstructionSupply()!=Craft.Get() ||
            !Hero->GetDeliverySelectionStatus().Contains(TEXT("可用0 | 委托留1")))return Finish(false,TEXT("weave-hold"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RESERVED PASS input=1 fiber=2 available=0 held=1"));
        Phase=7;At=LastTime;
        Photo(TEXT("Reserved"),TableAim());
        return true;
    }

    // 仅在专用受阻测试中放置实体挡板。与伙伴备料共用网格和碰撞。
    TWeakObjectPtr<AStaticMeshActor> GatherScreen;
    AStaticMeshActor* BlockBank(const FVector& Radial,double Offset=90)
    {
        auto* Block=World->SpawnActor<AStaticMeshActor>();
        if(!Block)return nullptr;
        auto* Mesh=Block->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        const FVector Center=Reed->GetActorLocation()+Radial*Offset+FVector(0,0,40);
        Block->SetActorTransform(FTransform(Radial.Rotation(),Center,FVector(.20,.74,1.8)));
        GatherScreen=Block;
        return Block;
    }

    // 先检查角色、准星与胶囊通路，移动完成后仍必须由采集系统确认视线。
    bool StepBesideReed(int32 Destination)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReedSide),false,Hero);
        const FVector Center=Reed->GetActorLocation();
        auto Clear=[&](const FVector& From)
        {
            FHitResult Obstacle;
            return World->LineTraceSingleByChannel(Obstacle,From,Center,ECC_Visibility,Query) &&
                Obstacle.GetActor()==Reed.Get();
        };
        const auto* Shape=Hero->GetCapsuleComponent();
        const float Radius=Shape->GetScaledCapsuleRadius();
        const float Half=Shape->GetScaledCapsuleHalfHeight();
        const auto ViewOffset=Hero->FirstPersonCamera->GetComponentLocation()-LastH;
        const FVector Axis=(LastH-Center).GetSafeNormal2D();
        for(int32 Step:{1,-1,2,-2,3,-3})
        {
            const FVector Candidate=Center+Axis.RotateAngleAxis(55.f*Step,FVector::UpVector)*165+FVector(0,0,40);
            FHitResult Obstacle;
            if(!Clear(Candidate) || !Clear(Candidate+ViewOffset) ||
                World->SweepSingleByChannel(Obstacle,LastH,Candidate,FQuat::Identity,ECC_Pawn,
                    FCollisionShape::MakeCapsule(Radius,Half-1),Query))continue;
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_SHIFT clear=1 goal=%s"),*Candidate.ToString());
            return Plan(Candidate,Destination);
        }
        return false;
    }

    bool HandScreen=false;
    FVector BeforeStep;
    bool BeginBankGather()
    {
        if(!GatherAtBank())return false;
        if(!HandScreen || Phase!=3)return true;
        const FVector Center=Reed->GetActorLocation();
        BeforeStep=LastH;
        auto* Block=BlockBank((LastH-Center).GetSafeNormal2D());
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(HandScreen),false,Hero);
        if(!Block || !World->LineTraceSingleByChannel(Hit,LastH,Center,ECC_Visibility,Q) || Hit.GetActor()!=Block ||
            Block->GetStaticMeshComponent()->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block || Reed->CanReach(Hero,300) ||
            Hero->GetDistanceTo(Reed.Get())>300 || !Hero->Gathering->IsGathering() || Reed->Remaining!=8 ||
            Hero->Inventory->Count(Fiber)!=1 || Reed->HarvestCooldown<=0)return Finish(false,TEXT("hand-screen"));
        UE_LOG(LogTemp,Display,TEXT("CF_HAND_SCREEN PASS interrupted=1 bag=1 reed=8 cooldown=%.3f"),Reed->HarvestCooldown);
        Phase=61;return true;
    }

    bool AfterHandScreen()
    {
        if(!HandScreen || !GatherScreen.IsValid() || !GatherScreen->GetActorEnableCollision() || LastTime-At>8 ||
            Hero->Gathering->IsGathering())return Finish(false,TEXT("hand-cancel"));
        const FVector Center=Reed->GetActorLocation();
        if(Phase==63)
        {
            if(Hero->Inventory->Count(Fiber)!=2 || Reed->Remaining!=7 || !Hero->SaveProgress(TEXT("PatioHand")))
                return Finish(false,TEXT("hand-save"));
            return Finish(true,TEXT("patio-hand"));
        }
        if(Hero->Inventory->Count(Fiber)!=1 || Reed->Remaining!=8)return Finish(false,TEXT("hand-loss"));
        if(Phase==61)
        {
            if(!Hero->Feedback.Contains(TEXT("采集受阻")) || Reed->CanReach(Hero,300))
                return Finish(false,TEXT("hand-warning"));
            if(Photo(TEXT("HandStopped"),Center) || LastTime-At<1.3 || Reed->HarvestCooldown>0)return true;
            if(!CFInputQA::Release(Hero,EKeys::M))return Finish(false,TEXT("hand-release"));
            UE_LOG(LogTemp,Display,TEXT("CF_HAND_STOP PASS bag=1 reed=8 cooled=1 stopped=1"));
            return StepBesideReed(62) || Finish(false,TEXT("hand-side"));
        }
        const int32 R=Move();
        if(R<0)return Finish(false,TEXT("hand-walk"));
        if(!R)return true;
        Face(Center);
        if(FVector::Dist2D(LastH,BeforeStep)<90 || Hero->TraceResource()!=Reed.Get() || !Reed->CanReach(Hero,300) ||
            !CFInputQA::Press(Hero,EKeys::M) || !Hero->Gathering->IsGathering() || !CFInputQA::Release(Hero,EKeys::M) ||
            Hero->Inventory->Count(Fiber)!=2 || Reed->Remaining!=7 || !AuditSupply())return Finish(false,TEXT("hand-again"));
        UE_LOG(LogTemp,Display,TEXT("CF_HAND_AGAIN PASS bag=2 reed=7 visible=1 step=%.1f"),FVector::Dist2D(LastH,BeforeStep));
        Phase=63;Photo(TEXT("HandAgain"),Center);
        return true;
    }

    bool SupplyWalk()
    {
        if(Phase==31)
        {
            Face(Brush->GetActorLocation());
            FHitResult Blocker;FCollisionQueryParams Params(SCENE_QUERY_STAT(BrushSupply),false,Hero);
            World->LineTraceSingleByChannel(Blocker,LastH,Brush->GetActorLocation(),ECC_Visibility,Params);
            if(!Cast<AWorkStation>(Blocker.GetActor()) || Hero->TraceResource()!=Brush.Get() || Brush->CanReach(Hero,300) ||
                !CFInputQA::Press(Hero,EKeys::M) || !CFInputQA::Release(Hero,EKeys::M) ||
                !Hero->Feedback.Contains(TEXT("受阻")) || InitialBrush!=Brush->Remaining || Hero->Inventory->Count(Material))
                return Finish(false,TEXT("supply-brush-blocker"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_OBSTACLE PASS distance=%.2f retained=24 blocked=%s"),Hero->GetDistanceTo(Brush.Get()),*GetNameSafe(Blocker.GetActor()));
            Photo(TEXT("BlockedBrush"),Brush->GetActorLocation());Phase=32;return true;
        }
        if(Phase==32)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Phase=0;
            return Plan(Brush->GetActorLocation()+FVector(160,150,40),1) || Finish(false,TEXT("supply-side-plan"));
        }
        if(Phase==33)
        {
            if(HeroTravel<240 || !Hero->SaveProgress(TEXT("PatioBrush")))return Finish(false,TEXT("supply-side-save"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_SIDE PASS stock=23 bag=1 travel=%.1f"),HeroTravel);
            return Finish(true,TEXT("patio-side"));
        }
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(390,580,40),0) || Finish(false,TEXT("supply-north"));
        }
        if(Phase==0 || Phase==1 || Phase==2 || Phase==4 || Phase==5 || Phase==6)
        {
            const int32 Status=Move();
            if(Status<0){TraceEntrance();return Finish(false,TEXT("supply-walk"));}
            if(!Status)return true;
            if(Phase==0)return Plan(Brush->GetActorLocation()+FVector(160,150,40),1) || Finish(false,TEXT("supply-wood-plan"));
            if(Phase==1)
            {
                Face(Brush->GetActorLocation());
                if(Hero->TraceResource()!=Brush.Get() || !CFInputQA::Press(Hero,EKeys::M) ||
                    !CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Material)!=1 ||
                    InitialBrush-Brush->Remaining!=1)return Finish(false,TEXT("supply-wood"));
                if(BrushFixture)
                {
                    Phase=33;Photo(TEXT("ClearBrush"),Brush->GetActorLocation());return true;
                }
                return Plan(Reed->GetActorLocation()+FVector(150,-160,40),2) || Finish(false,TEXT("supply-reed-plan"));
            }
            if(Phase==2){Phase=21;At=LastTime;return BeginBankGather();}
            if(Phase==4){Phase=41;At=LastTime;return true;}
            if(Phase==5)return Plan(FVector(250,30,40),6) || Finish(false,TEXT("supply-bench-plan"));
            return LoadWeave();
        }
        if(Phase==21)return BeginBankGather();
        if(Phase>=61 && Phase<=63)return AfterHandScreen();
        if(Phase==3)
        {
            Face(Reed->GetActorLocation());
            if(Hero->Inventory->Count(Fiber)<2)
            {
                if(!Hero->Gathering->IsGathering() || LastTime-At>8)return Finish(false,TEXT("supply-reed-block"));
                return true;
            }
            if(!CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Fiber)!=2 || InitialReed-Reed->Remaining!=2)
                return Finish(false,TEXT("supply-reed-release"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_GATHER PASS material=1 fiber=2 brush=%d reed=%d"),Brush->Remaining,Reed->Remaining);
            return Plan(FVector(-590,-750,40),4) || Finish(false,TEXT("supply-post-plan"));
        }
        if(Phase==41)
        {
            if(LastTime-At>70)return Finish(false,TEXT("supply-pantry-time"));
            Face(Farm->GetActorLocation());
            if(Farmer->Experience!=50 || Farm->StoredFood || Pet->CarriedFood || !Pet->IsWaitingAtTransport() || Pet->FeedingSite.IsValid())return true;
            if(!Delivered || !ChooseWorker() || Pet->Experience!=28+Delivered)return Finish(false,TEXT("supply-selector"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RESIDENTS PASS crops=3 eaten=%d trough=%d runs=%d xp=%d farmer=50"),
                Eaten,Trough->StoredFood,Delivered,Pet->Experience);
            return Plan(FVector(455,-1040,40),5) || Finish(false,TEXT("supply-post-around"));
        }
        if(Phase==7)
        {
            Face(TableAim());
            if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                !Pet->IsWaitingAtTransport() || !CFInputQA::ShiftPress(Hero,EKeys::E) ||
                Craft->GetCraftHelper()!=Pet.Get() || Pet->GetCraftReturnPost()!=Post.Get())
                return Finish(false,TEXT("supply-help"));
            At=LastTime;Phase=8;
            return true;
        }
        if(Phase==8)
        {
            if(LastTime-At>60 || Craft->CraftRecipeId!=TEXT("WeaveSupplies") || Pet->GetCraftReturnPost()!=Post.Get())
                return Finish(false,TEXT("supply-work"));
            if(Craft->CraftWork<2 || Photo(TEXT("Weaving"),TableAim()))return true;
            if(Craft->CraftWork>=8 || HeroTravel<4500 || PetTravel<800 || !Hero->SaveProgress(TEXT("PatioWeaving")))
                return Finish(false,TEXT("supply-weave-save"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_WEAVE PASS work=%.3f travel=%.1f/%.1f xp=%d"),Craft->CraftWork,HeroTravel,PetTravel,Pet->Experience);
            return Finish(true,TEXT("patio-weaving"));
        }
        return Finish(false,TEXT("supply-walk-phase"));
    }

    bool BuildFromTable()
    {
        if(Phase==10)
        {
            if(LastTime-At>60)return Finish(false,TEXT("weave-time"));
            if(!Craft->CraftRecipeId.IsNone())
            {
                if(Craft->CraftWork<WorkBefore || Craft->GetCraftHelper()!=Pet.Get() || Pet->WorkSite!=Craft.Get())
                    return Finish(false,TEXT("weave-interrupted"));
                WorkBefore=Craft->CraftWork;
                return true;
            }
            if(Pet->WorkSite!=Post.Get() || Pet->GetCraftReturnPost() || Craft->CraftInventory->Count(Material)!=4 ||
                !ChooseWorker())return Finish(false,TEXT("weave-select"));
            if(ReserveOrder)
            {
                if(!QueueTableOrder(TEXT("WeaveSupplies")))return Finish(false,TEXT("supply-second-order"));
                OrderPlaced=true;
            }
            Face(TableAim());
            if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) ||
                Hero->GetConstructionSupply()!=Craft.Get() || Hero->GetDeliveryCrate() ||
                !Hero->GetDeliverySelectionStatus().Contains(ReserveOrder?TEXT("可用3 | 委托留1"):TEXT("可用4 | 委托留0")))return Finish(false,TEXT("weave-v"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_READY PASS woven=4 crate=0 selected=1 xp=%d"),Pet->Experience);
            Phase=11;At=LastTime;
            Photo(TEXT("Supply"),TableAim());
            return true;
        }
        if(Phase==11)
        {
            if(LastTime-At>60)return Finish(false,TEXT("supply-out-of-way"));
            if(!Pet->IsWaitingAtTransport() || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(Observer(),12) || Finish(false,TEXT("supply-view"));
        }
        const FVector Aim(150,55,-30);
        if(Phase==12)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("supply-approach"));
            if(!R)return true;
            Face(Aim);
            if(!CFInputQA::Press(Hero,EKeys::B) || !CFInputQA::Press(Hero,EKeys::Eight))return Finish(false,TEXT("supply-build-input"));
            for(int32 I=0;Hero->HomeBuilding->Selected!=EHomeModuleKind::Fence && I<static_cast<int32>(EHomeModuleKind::Count);++I)
                if(!CFInputQA::Press(Hero,EKeys::V))return Finish(false,TEXT("supply-part-input"));
            if(Hero->HomeBuilding->Selected!=EHomeModuleKind::Fence || !CFInputQA::Press(Hero,EKeys::Nine) ||
                !Hero->GetDeliverySelectionStatus().Contains(TEXT("B退出建造后")) ||
                !Hero->HomeBuilding->GetHint().Contains(TEXT("背包还差4份材料")))return Finish(false,TEXT("supply-rotate"));
            Shift(true);Phase=13;At=LastTime;
            return true;
        }
        if(Phase==13)
        {
            Face(Aim);Hero->HomeBuilding->UpdatePreview();
            const auto* Actor=Hero->HomeBuilding->GetPreview();
            if(!CastChecked<APlayerController>(Hero->GetController())->IsInputKeyDown(EKeys::RightShift) || !Actor || Actor->IsHidden() ||
               !Actor->GetActorTransform().Equals(TargetFence(),.1) || !Hero->HomeBuilding->GetHint().Contains(TEXT("可以建造：左键放施工架")))
            {
                if(LastTime-At<2)return true;
                UE_LOG(LogTemp,Display,TEXT("CF_BENCH_PREVIEW actual=%s reason=%s"),Actor?*Actor->GetActorTransform().ToString():TEXT("none"),*Hero->HomeBuilding->GetHint());
                return Finish(false,TEXT("supply-preview"));
            }
            if(Photo(TEXT("EastPlan"),Aim))return true;
            if(!CFInputQA::Action(Hero,TEXT("Attack"),EKeys::LeftMouseButton))return Finish(false,TEXT("supply-place"));
            Shift(false);
            if(!CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive())return Finish(false,TEXT("supply-exit"));
            for(TActorIterator<AHomeModule> It(World);It;++It)
                if(It->bUnderConstruction && !It->bPreview && !It->bStaged && It->GetActorTransform().Equals(TargetFence(),.1))Site=*It;
            if(!Site.IsValid() || Site->Definition->MaterialCost!=4 || Site->PaidMaterials!=0 ||
                Site->StorageInventory->Count(Material) || Site->ConstructionCrateId.IsValid())return Finish(false,TEXT("supply-cost"));
            SupplySiteId=Site->PersistentId;Phase=14;At=LastTime;
            return true;
        }

        if(Phase==14)
        {
            Face(SiteAim());
            if(AHomeModule::TraceConstruction(Hero)!=Site.Get())
            {
                if(LastTime-At<2)return true;
                return Finish(false,TEXT("supply-target"));
            }
            if(!Site->ConstructionStatus(Hero).Contains(ReserveOrder?TEXT("所选台还差1份材料"):TEXT("所选台备料充足")))return Finish(false,TEXT("supply-ui"));
            if(Photo(TEXT("StockReady"),SiteAim()))return true;
            if(Hero->GetDeliveryWorkshop()!=Craft.Get() || !Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                !CFInputQA::Press(Hero,EKeys::E) || Pet->Construction->GetSite()!=Site.Get() ||
                Site->ConstructionCrateId!=CraftId || Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind ||
                Pet->WorkSite || !Site->ConstructionStatus().Contains(ReserveOrder?TEXT("制作台可用3 | 委托留1"):TEXT("制作台可用4")))return Finish(false,TEXT("supply-assignment"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_ASSIGN PASS id=%s site=%s kind=%d source=%s stock=4"),
                *PetId.ToString(),*SupplySiteId.ToString(),Site->ConstructionSourceKind,*CraftId.ToString());
            At=LastTime;Phase=15;StartWalk=PetTravel;
            Photo(TEXT("Dispatch"),SiteAim());
            return true;
        }
        if(ReserveOrder && Phase>=15)return HoldLastMaterial();
        if(Phase==15)
        {
            if(LastTime-At>65 || Pet->Construction->GetSite()!=Site.Get() || Site->StorageInventory->Count(Material))
                return Finish(false,TEXT("supply-first-run"));
            if(!Pet->Cargo->Count())
            {
                // 两位工人迎面堵住时保留现场。诊断存档本身不是成功证据，仍须满足原取料与时限。
                if(VelocityP.Size2D()>5 || VelocityFarmer.Size2D()>5 || Pet->GetDistanceTo(Farmer.Get())>130 ||
                    Farmer->GetDistanceTo(Farm.Get())<=220 || Pet->Activity!=ECreatureActivity::Work)StillSince=-1;
                else if(StillSince<0)StillSince=LastTime;
                else if(!CrossingSaved && LastTime-StillSince>2)
                {
                    if(!Hero->SaveProgress(TEXT("PatioBlockedCrossing")))return Finish(false,TEXT("crossing-snapshot"));
                    CrossingSaved=true;
                    UE_LOG(LogTemp,Display,TEXT("CF_BENCH_CROSSING stopped=%.2f worker=%s farmer=%s distance=%.2f stamina=%.2f"),
                        LastTime-StillSince,*LastP.ToString(),*LastFarmer.ToString(),Pet->GetDistanceTo(Farmer.Get()),Pet->Stamina);
                }
                return true;
            }
            if(Pet->Cargo->Count()!=3 || Craft->CraftInventory->Count(Material)!=1 || PetTravel-StartWalk<500 ||
                Pet->GetDistanceTo(Craft.Get())>221 || !Site->ConstructionStatus().Contains(TEXT("伙伴携料3 | 制作台可用1")) ||
                !Hero->SaveProgress(TEXT("PatioSupplyLoad")))return Finish(false,TEXT("supply-first-load"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_LOAD PASS table=1 cargo=3 delivered=0 crate=0 walk=%.1f"),PetTravel-StartWalk);
            return Finish(true,TEXT("patio-load"));
        }
        return Finish(false,TEXT("supply-site-phase"));
    }

    bool FinishSupply()
    {
        const int32 Current=Pet->Cargo->Count();
        const int32 Paid=Site->PaidMaterials;
        const int32 Waiting=Site->StorageInventory->Count(Material);
        const int32 OnTable=Craft->CraftInventory->Count(Material);
        const int32 Remainder=Deposit?1:0;
        if(Deposit && !CheckDeliveryPanel(Current,Waiting))return Finish(false,TEXT("deposit-panel"));
        if(LastTime-At>90)return Finish(false,TEXT("supply-delivery-time"));
        if(Site->bUnderConstruction)
        {
            if(Pet->Construction->GetSite()!=Site.Get() || Pet->WorkSite || Site->ConstructionCrateId!=CraftId ||
                Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Paid || Waiting<LastDelivery)
                return Finish(false,TEXT("supply-job"));
            if(Current>LastCarry)
            {
                if(LastCarry || Current!=1 || Loads!=1 || Waiting!=3 || OnTable!=Remainder ||
                    Pet->GetDistanceTo(Craft.Get())>221)return Finish(false,TEXT("supply-last-load"));
                ++Loads;
                UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RELOAD PASS table=%d cargo=1 delivered=3 trips=2"),OnTable);
            }
            if(Waiting>LastDelivery)
            {
                if(Current || Waiting-LastDelivery!=LastCarry || Waiting!=(Loads==1?3:4) ||
                    Pet->GetDistanceTo(Site.Get())>221)return Finish(false,TEXT("supply-drop"));
                UE_LOG(LogTemp,Display,TEXT("CF_BENCH_DROP PASS amount=%d delivered=%d travel=%.1f"),LastCarry,Waiting,PetTravel);
            }
            LastCarry=Current;LastDelivery=Waiting;
            if(!Worked && Current==3){Photo(TEXT("Loaded"),SiteAim());Worked=true;}
            if(Site->ConstructionWork>0)
            {
                if(Loads!=2 || Waiting!=4 || Current || OnTable!=Remainder)return Finish(false,TEXT("supply-spend"));
                Ready=true;
                if(Site->ConstructionWork>1)Photo(TEXT("Building"),SiteAim());
            }
            return true;
        }
        if(!Ready || Loads!=2 || LastDelivery!=4 || Paid!=4 || OnTable!=Remainder || (Deposit && !PanelClosed) || Current || Waiting ||
            Site->ConstructionCrateId.IsValid() || Site->ConstructionSourceKind || Site->ConstructionWork!=0 ||
            Pet->Construction->GetSite() || Pet->Activity!=ECreatureActivity::Follow || (!ResumeOrder && PetTravel<100))
            return Finish(false,TEXT("supply-settle"));
        if(Phase==19)
        {
            Phase=20;At=LastTime;
            Photo(TEXT("Finished"),SiteAim());
            return true;
        }
        if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        const int32 FoodBefore=Trough->StoredFood;
        if(!Hero->SaveProgress(TEXT("PatioBuilt")) || !Hero->LoadProgress(TEXT("PatioBuilt")) || !Bind() || !BindSupply() ||
            Pet->Construction->GetSite() || !LastP.Equals(Pet->GetActorLocation(),.1) || !LastH.Equals(Hero->GetActorLocation(),.1) ||
            !Site.IsValid() || Site->bUnderConstruction || Site->PaidMaterials!=4 || Site->ConstructionCrateId.IsValid() ||
            Site->ConstructionSourceKind || Trough->StoredFood!=FoodBefore || !AuditSupply())
            return Finish(false,TEXT("supply-final-read"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_BUILT PASS modules=10 cost=4 trips=2 stock=%d crate=0 restored=1 travel=%.1f"),OnTable,PetTravel);
        // 从缺料档继续时，工人可能恰站在两个目标的交集。必须在交付后实际跟随出院。
        if(ResumeOrder){Phase=25;At=LastTime;return true;}
        return Finish(true,TEXT("patio-built"));
    }

    bool CheckBuiltFence()
    {
        if(!Site.IsValid() || !Site->GetActorEnableCollision() || Site->bUnderConstruction ||
            Site->PaidMaterials!=4 || Site->ConstructionCrateId.IsValid() || Site->ConstructionSourceKind ||
            Pet->Activity!=ECreatureActivity::Follow || Pet->Construction->GetSite() || Pet->Cargo->Count() ||
            Craft->CraftInventory->Count(Material)!=int32(Deposit) || (Deposit?!KeptOrder():!Craft->CraftRecipeId.IsNone()) ||
            !OriginalHome())return false;
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(PatioRails),false,Hero);
        // 两根横梁、两根立柱都必须阻挡，且不可把整个栅栏当作实墙。
        const auto Blocked=[&](double Y,double Z)
        {
            return World->LineTraceSingleByChannel(Hit,FVector(225,Y,Z),FVector(175,Y,Z),ECC_Visibility,Q) &&
                Hit.GetActor()==Site.Get();
        };
        return Blocked(0,70) && Blocked(0,10) && Blocked(190,40) && Blocked(-190,40) && !Blocked(0,40);
    }

    bool WalkFinishedHome()
    {
        if(!CheckBuiltFence() || LastTime-At>70)return Finish(false,TEXT("supply-home-structure"));
        if(Phase==25)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Photo(TEXT("Reopened"),FVector(200,0,70)) || FPlatformTime::Seconds()<ShotUntil)return true;
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RAILS PASS beams=2 posts=2 gap=1 restored=1"));
            return Plan(FVector(385,530,40),26) || Finish(false,TEXT("supply-east-walk"));
        }
        if(Phase>=26 && Phase<=30)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("supply-route-block"));
            if(!R)return true;
            if(Phase==26)return Plan(FVector(-680,550,40),27) || Finish(false,TEXT("supply-north-walk"));
            if(Phase==27)return Plan(FVector(-710,-400,40),28) || Finish(false,TEXT("supply-west-walk"));
            if(Phase==28)return Plan(FVector(-50,-400,60),29) || Finish(false,TEXT("supply-route-door"));
            if(Phase==29)
            {
                if(LastH.X<=-140 || LastH.Z<50 || FMath::Abs(LastH.Y+400)>140)return Finish(false,TEXT("supply-interior"));
                const FVector Look=Crate->GetActorLocation()+FVector(0,0,40);
                Face(Look);
                if(Photo(TEXT("OldRoom"),Look) || FPlatformTime::Seconds()<ShotUntil)return true;
                if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->GetCrate()!=Crate.Get() ||
                    Crate->StorageInventory->Count(Material) || !CFInputQA::Press(Hero,EKeys::E) ||
                    Hero->Storage->IsOpen())return Finish(false,TEXT("supply-old-box"));
                UE_LOG(LogTemp,Display,TEXT("CF_BENCH_ROOM PASS entered=1 crate=0 closed=1"));
                return Plan(FVector(-860,-400,40),30) || Finish(false,TEXT("supply-route-west"));
            }
            Phase=40;
        }
        if(Pet->GetDistanceTo(Hero)>300 || LastP.X>=-600 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(Photo(TEXT("Reunited"),LastP) || FPlatformTime::Seconds()<ShotUntil)return true;
        if(HeroTravel<2400 || PetTravel<600 || LastH.X>=-650 || !Hero->SaveProgress(TEXT("PatioWalked")) ||
           !Hero->LoadProgress(TEXT("PatioWalked")) || !Bind() || !BindSupply() ||
           !LastP.Equals(Pet->GetActorLocation(),.1) || !LastH.Equals(Hero->GetActorLocation(),.1) ||
           !LastFarmer.Equals(Farmer->GetActorLocation(),.1) || !AuditSupply() || !CheckBuiltFence())
            return Finish(false,TEXT("supply-outside"));
        if(Deposit)
        {
            if(FConstructionSupply::Inspect(Craft.Get()).WorkshopHint()!=TEXT("材料：委托留1 | 施工可用0") ||
                Hero->Inventory->Count(Material) || Brush->Remaining!=22)return Finish(false,TEXT("deposit-final"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_KEPT PASS paid=4 order=1 stock=1 fiber=0 cargo=0 restored=1"));
        }
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_EXIT PASS exited=1 followed=1 farmer=1 restored=1 travel=%.1f/%.1f"),HeroTravel,PetTravel);
        return Finish(true,TEXT("patio-walked"));
    }

    bool RejectBadSupply()
    {
        const auto* Original=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        TArray<uint8> Before;
        if(!Original || !Hero->SaveProgress(TEXT("SupplyGood")) ||
            !UGameplayStatics::LoadDataFromSlot(Before,TEXT("SupplyGood"),0))return false;
        for(int32 I=0;I<18;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Original,GetTransientPackage());
            auto* Frame=Bad->HomeModules.FindByPredicate([&](const auto& R){return R.Id==SupplySiteId;});
            auto* Bench=Bad->Facilities.FindByPredicate([&](const auto& R){return R.Id==CraftId;});
            auto* Worker=Bad->Creatures.FindByPredicate([&](const auto& R){return R.Id==PetId;});
            if(!Frame || !Worker || !Bench || Frame->ConstructionCrateId!=CraftId || Worker->CargoItems.FindRef(Material)!=3)return false;
            switch(I)
            {
                case 0: Frame->ConstructionSourceKind=2;break;
                case 1: Frame->ConstructionSourceKind=0;break;
                case 2: Frame->ConstructionCrateId=CrateId;break;
                case 3: Frame->ConstructionCrateId=FarmId;break;
                case 4: Frame->ConstructionCrateId=FGuid::NewGuid();break;
                case 5: Frame->ConstructionCrateId.Invalidate();break;
                case 6: Bench->Id=CrateId;Frame->ConstructionCrateId=CrateId;break;
                case 7: Bad->FormatVersion=38;break;
                case 8: Worker->ConstructionModuleId.Invalidate();break;
                case 9: {auto Other=*Worker;Other.Id=FGuid::NewGuid();Bad->Creatures.Add(Other);break;}
                case 10: Worker->CargoItems.Add(Material,4);break;
                case 11: Frame->StoredItems.Add(Material,2);break;
                case 12: Worker->CargoItems={{Fiber,1}};break;
                case 13: Worker->Activity=ECreatureActivity::Follow;break;
                case 14: Worker->CarriedSeeds=1;break;
                case 15: Worker->WorkSiteId=CraftId;break;
                case 16: Worker->bOwned=false;break;
                case 17: {auto Duplicate=*Bench;Bad->Facilities.Add(Duplicate);break;}
            }
            TArray<uint8> After;
            if(!UGameplayStatics::SaveGameToSlot(Bad,TEXT("SupplyBad"),0) || Hero->LoadProgress(TEXT("SupplyBad")) ||
               !Craft.IsValid() || !Pet.IsValid() || !Site.IsValid() || Pet->Construction->GetSite()!=Site.Get() ||
               !Hero->SaveProgress(TEXT("SupplyAfter")) || !UGameplayStatics::LoadDataFromSlot(After,TEXT("SupplyAfter"),0) ||
               After!=Before || !AuditSupply())
            {UE_LOG(LogTemp,Error,TEXT("CF_BENCH_BAD index=%d"),I);return false;}
        }
        // 向原本正常的隔离槽尝试写入三种错误快照；失败时必须保留原始字节。
        for(int32 I=0;I<3;++I)
        {
            if(I==0)Site->ConstructionSourceKind=0;
            if(I==1)Pet->CarriedSeeds=1;
            if(I==2)Pet->WorkSite=Farm.Get();
            const bool Protected=!Hero->SaveProgress(TEXT("SupplyGood")) && Hero->Feedback.Contains(TEXT("原存档未覆盖"));
            Site->ConstructionSourceKind=FConstructionSupply::WorkshopKind;
            Pet->CarriedSeeds=0;
            Pet->WorkSite=nullptr;
            TArray<uint8> Data;
            if(!Protected || !UGameplayStatics::LoadDataFromSlot(Data,TEXT("SupplyGood"),0) || Data!=Before || !AuditSupply())return false;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REJECT PASS bad=18 protected=3 unchanged=1"));
        return true;
    }

    bool ReloadSupply()
    {
        Site.Reset();
        if(!Hero->LoadProgress(TEXT("FrontierSlot")) || !Bind() || !BindSupply())return false;
        const auto* Original=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* SavedPet=Original?Original->Creatures.FindByPredicate([&](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* SavedFarmer=Original?Original->Creatures.FindByPredicate([&](const auto& R){return R.Id==FarmerId;}):nullptr;
        if(!SavedPet || !SavedFarmer || !FMath::IsNearlyEqual(SavedPet->Nutrition,Pet->Nutrition) ||
            !FMath::IsNearlyEqual(SavedFarmer->Nutrition,Farmer->Nutrition) || !FMath::IsNearlyEqual(SavedPet->Stamina,Pet->Stamina) ||
            !SavedPet->Transform.GetLocation().Equals(Pet->GetActorLocation(),.1) ||
            !Original->PlayerTransform.GetLocation().Equals(Hero->GetActorLocation(),.1))return false;
        // 此处有意重新载入分支起点。与档内值核对，不能把重载恢复的饱食度算成这帧的进食。
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RESET old=%.5f/%.5f saved=%.5f/%.5f"),
            PreviousNutrition,PreviousFarmerNutrition,SavedPet->Nutrition,SavedFarmer->Nutrition);
        PreviousNutrition=SavedPet->Nutrition;PreviousFarmerNutrition=SavedFarmer->Nutrition;
        return Site.IsValid() && Pet->Construction->GetSite()==Site.Get() && Site->ConstructionCrateId==CraftId &&
            Site->ConstructionSourceKind==FConstructionSupply::WorkshopKind && !Site->StorageInventory->Count(Material) &&
            Pet->Cargo->Count()==3 && Craft->CraftInventory->Count(Material)==1 && AuditSupply();
    }

    bool SupplyRuleTick()
    {
        if(Phase==19)
        {
            if(!RejectBadSupply())return Finish(false,TEXT("supply-reject"));
            if(Hero->Building->DismantleStation(Craft.Get()) || !Hero->Feedback.Contains(TEXT("仍在供料")) ||
                Pet->Construction->Assign(Site.Get(),Crate.Get(),Hero) ||
                Pet->Construction->Assign(Site.Get(),Farm.Get(),Hero) ||
                Farmer->Construction->Assign(Site.Get(),Craft.Get(),Hero) ||
                Pet->Construction->GetSite()!=Site.Get() || Farmer->WorkSite!=Farm.Get() ||
                Site->ConstructionCrateId!=CraftId || !AuditSupply())return Finish(false,TEXT("supply-exclusive"));
            if(!ChooseWorker() || !CFInputQA::Press(Hero,EKeys::T) || Pet->Activity!=ECreatureActivity::Rest ||
                !Pet->bResumeWorkAfterRest || Pet->Construction->GetSite()!=Site.Get() ||
                !Hero->SaveProgress(TEXT("PatioBuilderRest")) || !Hero->LoadProgress(TEXT("PatioBuilderRest")) ||
                !Bind() || !BindSupply() || Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest ||
                Pet->Construction->GetSite()!=Site.Get() || Pet->Cargo->Count()!=3 ||
                !Site->ConstructionStatus().Contains(TEXT("伙伴休息中")) || !AuditSupply())return Finish(false,TEXT("supply-rest"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_PROTECT PASS exclusive=1 dismantle=1 rest=1 restored=1"));
            Phase=21;At=LastTime;
            Photo(TEXT("BuilderRest"),SiteAim());
            return true;
        }
        if(Phase==21)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            // 从携料休息状态取消尚未交料的工地，解除续工但不得打断休息或把在途物资退两次。
            Face(SiteAim());
            if(Pet->Activity!=ECreatureActivity::Rest || AHomeModule::TraceConstruction(Hero)!=Site.Get() ||
                !CFInputQA::Press(Hero,EKeys::X) || Pet->Construction->GetSite() || Pet->bResumeWorkAfterRest ||
                Pet->Activity!=ECreatureActivity::Rest || !Hero->Feedback.Contains(TEXT("已退回0份材料")) ||
                !Hero->Feedback.Contains(TEXT("仍携带3份")) || Pet->Cargo->Count()!=3 || Hero->Inventory->Count(Material) ||
                Craft->CraftInventory->Count(Material)!=1 || !HouseMatches(HomeLayout::Collect(World),0) ||
                !Hero->SaveProgress(TEXT("SupplyRestCancel")))return Finish(false,TEXT("supply-rest-x"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REST_X PASS rest=1 resume=0 refund=0 cargo=3 stock=1"));
            if(!ReloadSupply())return Finish(false,TEXT("supply-reload-branch"));
            if(!ChooseWorker())return Finish(false,TEXT("supply-reselect"));
            if(!CFInputQA::Press(Hero,EKeys::F) ||
                Pet->Construction->GetSite() || Pet->Cargo->Count()!=3 || Pet->Activity!=ECreatureActivity::Follow ||
                Site->ConstructionSourceKind || Site->ConstructionCrateId.IsValid() ||
                Hero->Building->DismantleStation(Craft.Get()) || !Hero->Feedback.Contains(TEXT("请取出")) ||
                !Hero->SaveProgress(TEXT("SupplyRecalled")) || !AuditSupply())return Finish(false,TEXT("supply-recall"));
            At=LastTime;Phase=22;
            return true;
        }
        if(Phase==22)
        {
            if(LastTime-At>35)return Finish(false,TEXT("supply-recover-position"));
            if(Pet->Cargo->Count()!=3 || Pet->Construction->GetSite() || Site->ConstructionCrateId.IsValid() ||
                !Site->bUnderConstruction || Craft->CraftInventory->Count(Material)!=1)return Finish(false,TEXT("supply-lost"));
            Face(Pet->GetActorLocation());
            if(Hero->TraceCreature()!=Pet.Get() || Hero->GetDistanceTo(Pet.Get())>585)return true;
            if(!CFInputQA::Press(Hero,EKeys::Z) || Pet->Cargo->Count() || Hero->Inventory->Count(Material)!=3 ||
                !AuditSupply())return Finish(false,TEXT("supply-recover"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RECALL PASS cargo=3 recovered=3 table=1 workerReleased=1"));
            return Finish(true,TEXT("patio-supply-rules"));
        }
        return Finish(false,TEXT("supply-check-phase"));
    }

    bool HoldLastMaterial()
    {
        const bool BeforePickup=Phase==15 && !Pet->Cargo->Count();
        const auto StockView=FConstructionSupply::Resolve(*Site);
        if(LastTime-At>55 || Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Craft->CraftRecipeId!=TEXT("WeaveSupplies") ||
            !Craft->bCraftUsesLocalStock || Craft->GetCraftHelper() || Craft->CraftWork!=0 || Craft->CraftInventory->Count(Material)!=(BeforePickup?4:1) ||
            StockView.Available()!=(BeforePickup?3:0) || StockView.Reserved!=1 ||
            Site->ConstructionWork!=0 || Site->PaidMaterials)return Finish(false,TEXT("supply-reservation"));
        const int32 InFrame=Site->StorageInventory->Count(Material);
        if(Phase==15)
        {
            if(!Pet->Cargo->Count())return true;
            if(InFrame || Pet->Cargo->Count()!=3 || PetTravel-StartWalk<500 || Pet->GetDistanceTo(Craft.Get())>221)
                return Finish(false,TEXT("supply-held-load"));
            Phase=16;At=LastTime;
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_PARTIAL PASS stock=4 held=1 taken=3"));
            return true;
        }
        if(Phase==16)
        {
            if(!InFrame && Pet->Cargo->Count()==3)return true;
            if(InFrame!=3 || Pet->Cargo->Count() || Pet->GetDistanceTo(Site.Get())>221)return Finish(false,TEXT("supply-held-drop"));
            At=LastTime;StandStamina=Pet->Stamina;Phase=17;
        }
        if(InFrame!=3 || Pet->Cargo->Count() || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina) ||
            !Site->ConstructionStatus().Contains(TEXT("缺料等待 | 制作台可用0，委托留1")))return Finish(false,TEXT("supply-held-tick"));
        if(LastTime-At<3.5 || Photo(TEXT("ReservedWait"),SiteAim()))return true;
        if(!Hero->SaveProgress(TEXT("PatioHeld")))return Finish(false,TEXT("supply-held-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_HOLD PASS stored=3 stock=1 reserved=1 cargo=0 stamina=%.3f seconds=%.2f"),StandStamina,LastTime-At);
        return Finish(true,TEXT("patio-held"));
    }

    // 同一张编织单贯穿外出、存料、交付、完工和回屋读档。检查原料，不能只看配方名。
    bool KeptOrder() const
    {
        return Craft->CraftRecipeId==TEXT("WeaveSupplies") && Craft->bCraftUsesLocalStock &&
            !Craft->GetCraftHelper() && Craft->CraftWork==0 && Craft->CraftInventory->Count(Fiber)==0 &&
            FConstructionSupply::Inspect(Craft.Get()).Reserved==int32(!TakeBack || Phase!=57);
    }

    bool GatherExtra()
    {
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Phase==55)return Plan(FVector(390,580,40),53) || Finish(false,TEXT("refill-return"));
        const int32 R=Move();
        if(R<0){TraceEntrance();return Finish(false,TEXT("refill-walk"));}
        if(!R)return true;
        if(Phase==51)return Plan(Brush->GetActorLocation()+FVector(160,150,40),52) || Finish(false,TEXT("refill-side"));
        if(Phase==52)
        {
            Face(Brush->GetActorLocation());
            if(Hero->TraceResource()!=Brush.Get() || !Brush->CanReach(Hero,300) ||
                Hero->Inventory->Count(Material) || Brush->Remaining!=23 || !CFInputQA::Press(Hero,EKeys::M) ||
                !CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Material)!=1 ||
                Brush->Remaining!=22 || !AuditSupply())return Finish(false,TEXT("refill-gather"));
            Phase=55;Photo(TEXT("ExtraWood"),Brush->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_EXTRA PASS brush=23->22 bag=1 held=1 stored=3"));
            return true;
        }
        if(Phase==53)return Plan(FVector(268,34,40),54) || Finish(false,TEXT("refill-table"));
        Face(TableAim());
        if(Phase!=54 || HeroTravel<2100 || Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())>300 ||
            Hero->Inventory->Count(Material)!=1 || !Hero->SaveProgress(TEXT("PatioRestock")))
            return Finish(false,TEXT("refill-arrival"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RETURN PASS bag=1 stored=3 held=1 stamina=%.3f walk=%.1f"),StandStamina,HeroTravel);
        return Finish(true,TEXT("patio-restock"));
    }

    bool DepositExtra()
    {
        if(Phase==23)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(TableAim());
            if(Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())>300 ||
                !CFInputQA::Press(Hero,EKeys::C) || !Hero->IsBackpackOpen() || !CFInputQA::Press(Hero,EKeys::E) ||
                Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Storage->GetSelection()!=static_cast<int32>(Material))
                return Finish(false,TEXT("deposit-open"));
            // 先存一次背包里没有的纤维。失败不能推进委托、给施工架补料或拿走玩家的材料。
            for(int32 I=0;I<static_cast<int32>(Fiber);++I)
                if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("deposit-down"));
            if(Hero->Storage->GetSelection()!=static_cast<int32>(Fiber) || !CFInputQA::Press(Hero,EKeys::Enter) ||
                !Hero->Feedback.Contains(TEXT("仓储未改变")) || !AuditSupply())return Finish(false,TEXT("deposit-empty"));
            for(int32 I=0;I<static_cast<int32>(Fiber);++I)
                if(!CFInputQA::Press(Hero,EKeys::Up))return Finish(false,TEXT("deposit-up"));
            At=LastTime;Phase=56;
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_EMPTY PASS rejected=1 held=1 stored=3 bag=1"));
        }
        if(Phase!=56 || Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Inventory->Count(Material)!=1 ||
            Hero->Storage->GetSelection()!=static_cast<int32>(Material) ||
            FConstructionSupply::Inspect(Craft.Get()).WorkshopHint()!=TEXT("材料：委托留1 | 施工可用0 | 在途0 | 需补1"))
            return Finish(false,TEXT("deposit-before"));
        if(Photo(TEXT("NeedOne"),TableAim()) || LastTime-At<1 || FPlatformTime::Seconds()<ShotUntil)return true;
        if(TakeBack)
        {
            if(!CFInputQA::Press(Hero,EKeys::BackSpace))return Finish(false,TEXT("takeback-key"));
            At=LastTime;Phase=57;
            return true;
        }
        if(!CFInputQA::Press(Hero,EKeys::Enter) || Hero->Inventory->Count(Material) ||
            Craft->CraftInventory->Count(Material)!=2 || !AuditSupply() || Pet->Construction->GetSite()!=Site.Get() ||
            Pet->Cargo->Count() || Site->StorageInventory->Count(Material)!=3 ||
            FConstructionSupply::Inspect(Craft.Get()).WorkshopHint()!=TEXT("材料：委托留1 | 施工可用1 | 在途0 | 待交料"))
            return Finish(false,TEXT("deposit-after"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_DEPOSIT PASS bag=0 stock=2 held=1 available=1 stored=3 reassigned=0"));
        Phase=19;At=LastTime;
        return true;
    }

    // 取出预留的反向操作独立验证，不作为试玩起点。
    bool Redeposit()
    {
        if(Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Storage->GetSelection()!=static_cast<int32>(Material) ||
            !FMath::IsNearlyEqual(Pet->Stamina,StandStamina) || Pet->Cargo->Count() ||
            Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Site->StorageInventory->Count(Material)!=3 ||
            Site->PaidMaterials || Site->ConstructionWork!=0)return Finish(false,TEXT("takeback-job"));
        if(Phase==57)
        {
            if(Craft->CraftInventory->Count(Material) || Hero->Inventory->Count(Material)!=2 ||
                FConstructionSupply::Inspect(Craft.Get()).WorkshopHint()!=TEXT("材料：委托留0（缺1） | 施工可用0 | 在途0 | 共需补2"))
                return Finish(false,TEXT("takeback-gap"));
            if(Photo(TEXT("TwoMissing"),TableAim()) || LastTime-At<1 || FPlatformTime::Seconds()<ShotUntil)return true;
            if(!CFInputQA::Press(Hero,EKeys::Enter))return Finish(false,TEXT("takeback-replace"));
            Phase=58;At=LastTime;
            if(!KeptOrder() || !AuditSupply())return Finish(false,TEXT("takeback-stock"));
        }
        if(!KeptOrder() || Phase!=58 || Craft->CraftInventory->Count(Material)!=1 || Hero->Inventory->Count(Material)!=1 ||
            FConstructionSupply::Inspect(Craft.Get()).WorkshopHint()!=TEXT("材料：委托留1 | 施工可用0 | 在途0 | 需补1"))
            return Finish(false,TEXT("takeback-reserved"));
        if(Photo(TEXT("OneMissing"),TableAim()) || LastTime-At<2 || FPlatformTime::Seconds()<ShotUntil)return true;
        if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || !Hero->SaveProgress(TEXT("PatioReheld")) ||
            !Hero->LoadProgress(TEXT("PatioReheld")) || !Bind() || !BindSupply() || !AuditSupply() ||
            !KeptOrder() || Pet->Construction->GetSite()!=Site.Get() || Pet->Cargo->Count() ||
            Site->ConstructionCrateId!=CraftId || Site->StorageInventory->Count(Material)!=3 ||
            Hero->Inventory->Count(Material)!=1 || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina))
            return Finish(false,TEXT("takeback-read"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REHELD PASS gap=2->1 stored=3 order=1 bag=1 held=1 unchanged=1 restored=1"));
        return Finish(true,TEXT("patio-reheld"));
    }

    bool CheckDeliveryPanel(int32 Cargo,int32 Waiting)
    {
        if(PanelClosed)return true;
        const FString Hint=FConstructionSupply::Inspect(Craft.Get()).WorkshopHint();
        if(Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Inventory->Count(Material))return false;
        if(Waiting==3)return Cargo==1?Hint==TEXT("材料：委托留1 | 施工可用0 | 在途1 | 待交料"):
            Hint==TEXT("材料：委托留1 | 施工可用1 | 在途0 | 待交料");
        if(Waiting!=4 || Cargo || Hint!=TEXT("材料：委托留1 | 施工可用0 | 在途0 | 已交齐"))return false;
        if(Photo(TEXT("Supplied"),TableAim()) || FPlatformTime::Seconds()<ShotUntil || Site->ConstructionWork<.7f)return true;
        if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return false;
        PanelClosed=true;
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_PANEL PASS shortage=1 available=1 transit=1 delivered=4 held=1"));
        return true;
    }

    bool ContinueHeld()
    {
        if(Phase>=19 && Phase<=20)return FinishSupply();
        if(LastTime-At>55 || Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Craft->CraftRecipeId!=TEXT("WeaveSupplies") ||
            !Craft->bCraftUsesLocalStock || Craft->CraftInventory->Count(Material)!=1 || Site->StorageInventory->Count(Material)!=3 ||
            Pet->Cargo->Count() || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina) || Site->ConstructionWork!=0 ||
            !Site->ConstructionStatus().Contains(TEXT("缺料等待 | 制作台可用0，委托留1")))return Finish(false,TEXT("supply-cold-wait"));
        if(Deposit)return DepositExtra();
        if(Refill && Phase!=23)return GatherExtra();
        if(Phase==23)
        {
            if(LastTime-At<3.5 || Photo(TEXT("ColdWait"),SiteAim()) || FPlatformTime::Seconds()<ShotUntil)return true;
            if(UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_WAIT PASS stored=3 reserved=1 stationary=1 seconds=%.2f"),LastTime-At);
            if(Refill)return Plan(FVector(390,580,40),51) || Finish(false,TEXT("refill-north"));
            return Plan(FVector(268,34,40),24) || Finish(false,TEXT("supply-unlock-path"));
        }
        const int32 R=Move();
        if(R<0)return Finish(false,TEXT("supply-unlock-move"));
        if(!R)return true;
        Face(TableAim());
        if(Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())>300 ||
            !CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::ShiftPress(Hero,EKeys::Enter) ||
            !CFInputQA::Press(Hero,EKeys::C) || !Craft->CraftRecipeId.IsNone() || Craft->bCraftUsesLocalStock ||
            FConstructionSupply::Resolve(*Site).Available()!=1 || Pet->Construction->GetSite()!=Site.Get() || !AuditSupply())
            return Finish(false,TEXT("supply-release"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_RELEASE PASS cancelled=1 available=1 reassigned=0 walked=%.1f"),HeroTravel);
        At=LastTime;Phase=19;Photo(TEXT("Released"),TableAim());
        return true;
    }

    bool CancelHeld()
    {
        if(Phase==23)
        {
            if(LastTime-At<1)return true;
            Face(SiteAim());
            if(AHomeModule::TraceConstruction(Hero)!=Site.Get() || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina) ||
                !Site->ConstructionStatus().Contains(TEXT("委托留1")) || !CFInputQA::Press(Hero,EKeys::X) ||
                (Site.IsValid() && !Site->IsActorBeingDestroyed()) || Pet->Construction->GetSite() ||
                !Hero->Feedback.Contains(TEXT("已取消施工，已退回3份材料")) || Hero->Inventory->Count(Material)!=3 ||
                Craft->CraftInventory->Count(Material)!=1 || FConstructionSupply::Inspect(Craft.Get()).Available()!=0 ||
                Craft->CraftRecipeId!=TEXT("WeaveSupplies"))return Finish(false,TEXT("supply-x-refund"));
            if(Pet->Activity!=ECreatureActivity::Follow || Pet->bResumeWorkAfterRest)
                return Finish(false,TEXT("supply-cancel-immediate"));
            SupplySiteId.Invalidate();Site.Reset();At=LastTime;Phase=44;
            Photo(TEXT("Refunded"),SiteAim());
            return true;
        }
        if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
        if(!Hero->Feedback.Contains(TEXT("已取消施工，已退回3份材料")) || Hero->Feedback.Contains(TEXT("已失效")) ||
            Pet->Activity!=ECreatureActivity::Follow || Pet->bResumeWorkAfterRest || Pet->Construction->GetSite() ||
            Pet->Cargo->Count() || !HouseMatches(HomeLayout::Collect(World),0) ||
            !Hero->SaveProgress(TEXT("PatioRefunded")) || !Hero->LoadProgress(TEXT("PatioRefunded")) ||
            !Bind() || !BindSupply() || !AuditSupply() || Hero->Inventory->Count(Material)!=3 ||
            Craft->CraftInventory->Count(Material)!=1 || FConstructionSupply::Inspect(Craft.Get()).Reserved!=1 ||
            Craft->CraftRecipeId!=TEXT("WeaveSupplies") || Pet->Construction->GetSite() ||
            Pet->Activity!=ECreatureActivity::Follow)return Finish(false,TEXT("supply-x-read"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REFUND PASS cancel=1 bag=3 order=1 table=1 cargo=0 crate=0 modules=9 restored=1"));
        return Finish(true,TEXT("patio-refunded"));
    }

    // 使用正常第九段存档读取携物者；新存档应能在完全独立的进程继续，不能只核对字段。
    bool SaveBuilderRest()
    {
        if(Phase==19)
        {
            if(!ChooseWorker())return Finish(false,TEXT("supply-break-select"));
            // 没有瞄准可交互对象时，E 的就近派工也不能把有货工人从工地摘走。
            Face(Hero->GetActorLocation()+FVector(60,0,700));
            if(Hero->TraceFacility() || AHomeModule::TraceConstruction(Hero) || !CFInputQA::Press(Hero,EKeys::E) ||
                !Hero->Feedback.Contains(TEXT("携料")) || Pet->Construction->GetSite()!=Site.Get() ||
                Pet->Activity!=ECreatureActivity::Work || Pet->Cargo->Count()!=3 || Pet->WorkSite)
                return Finish(false,TEXT("supply-fallback"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_NEAREST PASS work=1 cargo=3 unchanged=1"));
            if(!CFInputQA::Press(Hero,EKeys::T) || Pet->Activity!=ECreatureActivity::Rest ||
                !Pet->bResumeWorkAfterRest || !Site->ConstructionStatus().Contains(TEXT("伙伴休息中")) ||
                !Hero->SaveProgress(TEXT("PatioResting")) || !Hero->LoadProgress(TEXT("PatioResting")) ||
                !Bind() || !BindSupply() || !Hero->Feedback.Contains(TEXT("指令暂停")) || !Hero->Feedback.Contains(TEXT("K全队")) ||
                Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest || Pet->Construction->GetSite()!=Site.Get() ||
                Site->ConstructionCrateId!=CraftId || Pet->Cargo->Count()!=3 || !AuditSupply())
                return Finish(false,TEXT("supply-rest-save"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_BREAK PASS cargo=3 delivered=0 table=1 selected=0 stamina=%.3f"),Pet->Stamina);
            Phase=40;At=LastTime;
            Photo(TEXT("Reselect"),SiteAim());return true;
        }
        if(LastTime-At<.5 || FPlatformTime::Seconds()<ShotUntil)return true;
        if(Pet->Stamina<=StandStamina || Pet->Activity!=ECreatureActivity::Rest ||
            !CFInputQA::Press(Hero,EKeys::F) || Pet->Construction->GetSite()!=Site.Get() || Farmer->WorkSite!=Farm.Get())
            return Finish(false,TEXT("supply-rest-scope"));
        return Finish(true,TEXT("patio-resting"));
    }

    // 另一路由玩家明确召回，仍有施工物资时不得把伙伴派去空等，交回材料后可以正常返岗。
    bool ChangeBuilderJob()
    {
        const FVector Aim=Post->GetActorLocation()+FVector(0,0,25);
        if(Phase==44)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            if(!CFInputQA::Press(Hero,EKeys::F) || Pet->Construction->GetSite() || Pet->WorkSite ||
                Pet->Activity!=ECreatureActivity::Follow || Pet->bResumeWorkAfterRest ||
                Site->ConstructionCrateId.IsValid() || Site->ConstructionSourceKind || Pet->Cargo->Count()!=3)
                return Finish(false,TEXT("supply-explicit-recall"));
            Face(Aim);
            if(!Hero->SaveProgress(TEXT("RecalledMaterial")) || Hero->TraceFacility()!=Post.Get() ||
                !CFInputQA::Press(Hero,EKeys::E) || Pet->WorkSite ||
                Pet->Activity!=ECreatureActivity::Follow || !Hero->Feedback.Contains(TEXT("按Z取回")))return Finish(false,TEXT("supply-unload-first"));
            Photo(TEXT("Unload"),Aim);Phase=47;At=LastTime;
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_UNLOAD PASS transport=0 follow=1 cargo=3 detached=1"));
            return true;
        }
        if(LastTime-At>40 || !Site.IsValid() || Site->ConstructionCrateId.IsValid() ||
            Pet->Construction->GetSite() || !Site->bUnderConstruction || Site->StorageInventory->Count(Material) ||
            Craft->CraftInventory->Count(Material)!=1)return Finish(false,TEXT("supply-reassign-state"));
        if(Phase==47)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            if(Pet->Cargo->Count()!=3 || Pet->Activity!=ECreatureActivity::Follow)return Finish(false,TEXT("supply-recall-cargo"));
            Face(Pet->GetActorLocation());
            if(Hero->TraceCreature()!=Pet.Get() || Hero->GetDistanceTo(Pet.Get())>560)return true;
            if(!CFInputQA::Press(Hero,EKeys::Z) || Pet->Cargo->Count() || Hero->Inventory->Count(Material)!=3 ||
                !AuditSupply() || PetTravel<250)return Finish(false,TEXT("supply-unloaded"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_GIVE PASS bag=3 table=1 cargo=0 walked=%.2f"),PetTravel);
            Phase=48;At=LastTime;Photo(TEXT("TakenBack"),Pet->GetActorLocation());return true;
        }
        if(Phase==48)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            Face(Aim);
            if(Hero->TraceFacility()!=Post.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                Pet->WorkSite!=Post.Get() || Pet->Activity!=ECreatureActivity::Work || Pet->Cargo->Count())
                return Finish(false,TEXT("supply-return-order"));
            Phase=49;At=LastTime;StartWalk=PetTravel;return true;
        }
        if(!Pet->IsWaitingAtTransport())return true;
        if(PetTravel-StartWalk<200 || Pet->WorkSite!=Post.Get() || Pet->Cargo->Count() ||
            Hero->Inventory->Count(Material)!=3 || !Hero->SaveProgress(TEXT("PatioReassigned")) ||
            !Hero->LoadProgress(TEXT("PatioReassigned")) || !Bind() || !BindSupply() || !AuditSupply() ||
            !Pet->IsWaitingAtTransport() || Pet->WorkSite!=Post.Get() || Pet->Construction->GetSite() ||
            Site->ConstructionCrateId.IsValid() || Site->ConstructionSourceKind || !Site->bUnderConstruction ||
            Site->StorageInventory->Count(Material) || Hero->Inventory->Count(Material)!=3 ||
            Craft->CraftInventory->Count(Material)!=1 || Farmer->WorkSite!=Farm.Get())
            return Finish(false,TEXT("supply-return-save"));
        UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REASSIGNED PASS transport=1 cargo=0 bag=3 table=1 frame=1 stored=0 restored=1 walk=%.1f"),
            PetTravel-StartWalk);
        return Finish(true,TEXT("patio-reassigned"));
    }

    bool ResumeBuilder()
    {
        if(Reassign && Phase>=44)return ChangeBuilderJob();
        if(Phase==19 || Phase==20)return FinishSupply();
        if(LastTime-At>45 || !Site.IsValid() || !Site->bUnderConstruction ||
            Pet->Construction->GetSite()!=Site.Get() || Site->ConstructionCrateId!=CraftId ||
            Site->ConstructionSourceKind!=FConstructionSupply::WorkshopKind || Pet->WorkSite)
            return Finish(false,TEXT("supply-rest-kept"));
        // 休息与玩家步行各有自己的时钟。逐帧核对休息，在首次转回工作时取证；
        // 不能等玩家走完后才用运料途中的位置和已消耗的体力推断醒来状态。
        if(!Woke)
        {
            if(Site->StorageInventory->Count(Material) || Site->ConstructionWork!=0 || Pet->Cargo->Count()!=3 ||
                Craft->CraftInventory->Count(Material)!=1 || PetTravel>40)return Finish(false,TEXT("supply-sleep-cargo"));
            if(Pet->Activity==ECreatureActivity::Rest)
            {
                if(!Pet->bResumeWorkAfterRest || Pet->Stamina<StandStamina || Pet->Stamina>=80)
                    return Finish(false,TEXT("supply-sleep-state"));
            }
            else
            {
                if(Phase<44 || Reassign || Pet->Activity!=ECreatureActivity::Work || Pet->bResumeWorkAfterRest ||
                    Pet->Stamina<80 || Pet->Nutrition<20 || LastTime-At<4 || LastTime-At+.1<(80-StandStamina)/4)
                    return Finish(false,TEXT("supply-rest-wake"));
                Woke=true;
                UE_LOG(LogTemp,Display,TEXT("CF_BENCH_WAKE PASS resumed=1 cargo=3 stamina=%.2f elapsed=%.2f walk=%.1f/%.1f phase=%d"),
                    Pet->Stamina,LastTime-At,HeroTravel,PetTravel,Phase);
            }
        }
        if(Phase==41)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest ||
                Pet->Stamina<=StandStamina || !ChooseWorker())return Finish(false,TEXT("supply-rest-resume"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_SLEEP PASS cargo=3 stock=1 stamina=%.3f->%.3f"),StandStamina,Pet->Stamina);
            Photo(TEXT("RestoredRest"),SiteAim());Phase=42;return true;
        }
        if(Phase==42)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            return Plan(FVector(270,-860,40),43) || Finish(false,TEXT("supply-rest-post-path"));
        }
        if(Phase==43)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("supply-rest-post-route"));
            if(!R)return true;
            // 在原站一侧回头看废料堆。与正式派工使用同样的八米视线，不能误触就近设施。
            Face(Supply->GetActorLocation());
            FHitResult Hit;
            const auto Eye=Hero->FirstPersonCamera->GetComponentLocation();
            FCollisionQueryParams Params(SCENE_QUERY_STAT(BuilderResourceOrder),false,Hero);
            World->LineTraceSingleByChannel(Hit,Eye,Eye+Hero->FirstPersonCamera->GetForwardVector()*800,ECC_Visibility,Params);
            if(Hit.GetActor()!=Supply.Get() || !CFInputQA::Press(Hero,EKeys::E) ||
                !Hero->Feedback.Contains(TEXT("携料")) || Pet->GetFieldResource() || Pet->Cargo->HasOrder() ||
                Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest ||
                Pet->Construction->GetSite()!=Site.Get() || Pet->Cargo->Count()!=3 || Supply->Remaining!=4)
                return Finish(false,TEXT("supply-resource-redirect"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_FIELD PASS supply=4 cargo=3 rest=1 unchanged=1"));
            const FVector Aim=Post->GetActorLocation()+FVector(0,0,25);
            Face(Aim);
            if(HeroTravel<800 || Hero->TraceFacility()!=Post.Get() || !Hero->IsCommandTarget(Pet.Get()) ||
                Hero->IsCommandTarget(Farmer.Get()) || Pet->Activity!=ECreatureActivity::Rest ||
                !CFInputQA::Press(Hero,EKeys::E))return Finish(false,TEXT("supply-rest-post-aim"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REDIRECT builder=%d post=%d rest=%d resume=%d cargo=%d walk=%.1f feedback=%s"),
                Pet->Construction->GetSite()==Site.Get(),Pet->WorkSite==Post.Get(),Pet->Activity==ECreatureActivity::Rest,
                Pet->bResumeWorkAfterRest,Pet->Cargo->Count(),HeroTravel,*Hero->Feedback);
            if(Pet->Construction->GetSite()!=Site.Get() || Pet->WorkSite || !Pet->bResumeWorkAfterRest ||
                Pet->Activity!=ECreatureActivity::Rest || Pet->Cargo->Count()!=3 || Site->ConstructionCrateId!=CraftId ||
                !Hero->Feedback.Contains(TEXT("携料")))return Finish(false,TEXT("supply-loaded-redirect"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_REDIRECT PASS guard=1 rest=1 cargo=3 farmer=1"));
            Phase=44;Photo(TEXT("Protected"),Aim);return true;
        }
        if(Phase==44)
        {
            if(FPlatformTime::Seconds()<ShotUntil)return true;
            // 用正常移动速度走回工地，不能为了等截图暂停伙伴的休息或恢复。
            return (Plan(Observer(),45) && CFInputQA::Release(Hero,EKeys::LeftShift)) ||
                Finish(false,TEXT("supply-rest-home-path"));
        }
        if(Phase==45)
        {
            const int32 R=Move();
            if(R<0)return Finish(false,TEXT("supply-rest-home-route"));
            // 即使玩家仍在返回途中，也不能漏掉第一次交料。
            if(!R)return !Woke || FinishSupply();
            if(HeroTravel<1600)return Finish(false,TEXT("supply-rest-walk"));
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_TRIP PASS home=1 walked=%.1f awake=%d cargo=%d worker=%.1f"),
                HeroTravel,Woke,Pet->Cargo->Count(),PetTravel);
            Face(SiteAim());Phase=46;
        }
        if(!Woke)return true;
        Phase=19;At=LastTime;return FinishSupply();
    }

    // 直接读取双方顶住时的真实现场，单独检查各自到岗，不靠前一段已走过的路程。
    bool CrossAndBuild()
    {
        if(!BackAtFarm && Farmer->GetDistanceTo(Farm.Get())<=220 && FVector::Dist2D(LastFarmer,FarmerOrigin)>180)
        {
            BackAtFarm=true;
            UE_LOG(LogTemp,Display,TEXT("CF_CROSSING_FARM PASS distance=%.2f moved=%.2f"),Farmer->GetDistanceTo(Farm.Get()),FVector::Dist2D(LastFarmer,FarmerOrigin));
        }
        if(Phase==50)
        {
            if(LastTime-At>65 || Pet->Construction->GetSite()!=Site.Get() || Site->StorageInventory->Count(Material) ||
                Site->ConstructionWork!=0 || Site->ConstructionCrateId!=CraftId)return Finish(false,TEXT("crossing-first-run"));
            if(!Pet->Cargo->Count())return true;
            if(Pet->Cargo->Count()!=3 || Craft->CraftInventory->Count(Material)!=1 || Pet->GetDistanceTo(Craft.Get())>221 ||
                PetTravel<450)return Finish(false,TEXT("crossing-take"));
            UE_LOG(LogTemp,Display,TEXT("CF_CROSSING_LOAD PASS cargo=3 table=1 walk=%.1f elapsed=%.2f"),PetTravel,LastTime-At);
            Loads=1;LastCarry=3;Phase=19;At=LastTime;
        }
        if(Phase==20 && (!BackAtFarm || Farmer->GetDistanceTo(Farm.Get())>220))return Finish(false,TEXT("crossing-farm"));
        return FinishSupply();
    }

    bool TickSupply()
    {
        if(!CheckMovement())return false;
        if(!AuditSupply())
        {
            if(Post.IsValid() && Supply.IsValid() && Trough.IsValid())TraceProduction();
            UE_LOG(LogTemp,Display,TEXT("CF_BENCH_AUDIT phase=%d stock=%d cargo=%d delivered=%d paid=%d eaten=%d trips=%d"),
                Phase,Craft->CraftInventory->Count(Material),Pet->Cargo->Count(),Site.IsValid()?Site->StorageInventory->Count(Material):-1,
                Site.IsValid()?Site->PaidMaterials:-1,Eaten,Delivered);
            return Finish(false,TEXT("supply-totals"));
        }
        if(LastTime>=NextStockTrace){NextStockTrace=LastTime+4;TraceProduction();}
        if(Crossing)return CrossAndBuild();
        if(BeginBreak)return SaveBuilderRest();
        if(ColdRest)return ResumeBuilder();
        if(TakeBack && (Phase==57 || Phase==58))return Redeposit();
        if(RefundCheck)return CancelHeld();
        if(Faults)return SupplyRuleTick();
        if(ResumeOrder)return Phase>=25 && Phase<=40?WalkFinishedHome():ContinueHeld();
        if(Hauling)return FinishSupply();
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        return Weaving?BuildFromTable():SupplyWalk();
    }
};
