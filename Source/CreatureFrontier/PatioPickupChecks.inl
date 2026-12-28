// 在隔离槽第一次采到纤维时分支。伪造的数据只用于验证拒收，实际派工都走按键。
struct FPickupChecks : FPatioPickup
{
    bool TickBlockedPickup()
    {
        if(!CheckMovement())return false;
        if(!One || LastTime-At>45 || HeroTravel>20 || !OnOrder() || !PickupLedger() ||
            Craft->CraftInventory->Count(Fiber))return Finish(false,TEXT("screen-job"));
        const FVector Node=Reed->GetActorLocation();
        const FVector Radial=(StartPoint-Node).GetSafeNormal2D();
        if(Phase==7)
        {
            // 仅供回归的实体障碍，不替换角色或资源，也不进入普通试玩链。
            const double Gap=FVector::Dist2D(StartPoint,Node);
            const bool Close=FParse::Param(FCommandLine::Get(),TEXT("CFPatioNearScreen"));
            if(Picked!=1 || (Close?Gap>=155:Gap<155))return Finish(false,TEXT("screen-source"));
            const double Offset=Close?62:90;
            if(Close)
            {
                // 近岸独立夹具：原尺寸实体板须完全落在芦苇和胶囊之间，且不与其他角色重叠。
                const auto* Visual=Reed->FindComponentByClass<UStaticMeshComponent>();
                if(!Visual)return Finish(false,TEXT("screen-resource"));
                const double FreeNode=Offset-10-Visual->Bounds.BoxExtent.GetMax();
                const double FreePet=Gap-Offset-10-Pet->GetCapsuleComponent()->GetScaledCapsuleRadius();
                const FVector Middle=Node+Radial*Offset+FVector(0,0,40);
                if(FreeNode<4 || FreePet<4 || World->OverlapAnyTestByObjectType(Middle,Radial.Rotation().Quaternion(),
                    FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeBox(FVector(10,37,90))))
                    return Finish(false,TEXT("screen-fit"));
                UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_CLOSE PASS no_overlap=1 gap=%.1f node=%.1f pet=%.1f"),Gap,FreeNode,FreePet);
            }
            auto* Block=BlockBank(Radial,Offset);
            if(!Block)return Finish(false,TEXT("screen-spawn"));
            auto* Mesh=Block->GetStaticMeshComponent();
            const FVector Center=Block->GetActorLocation();
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(TestGatherScreen),false,Pet.Get());
            if(!World->LineTraceSingleByChannel(Hit,LastP,Node,ECC_Visibility,Query) || Hit.GetActor()!=Block ||
                Reed->CanReach(Pet.Get(),220) || Pet->GetDistanceTo(Reed.Get())>220 ||
                Mesh->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block || !Reed->Remaining)
                return Finish(false,TEXT("screen-trace"));
            Phase=26;
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_SCREEN PASS blocked=1 held=1 reed=6 distance=%.1f blocker=%s"),
                Pet->GetDistanceTo(Reed.Get()),*GetNameSafe(Block));
            Photo(TEXT("Screen"),Center);return true;
        }
        if(!GatherScreen.IsValid() || !GatherScreen->GetActorEnableCollision())return Finish(false,TEXT("screen-lost"));
        if(Picked==1)return true;
        const double Side=FMath::Abs(FVector::DotProduct(LastP-Node,FVector(-Radial.Y,Radial.X,0)));
        if(Phase==26)
        {
            if(Picked!=2 || PetTravel<70 || Side<60 || Pet->Cargo->Count()!=2 || !Reed->CanReach(Pet.Get(),220) ||
                !Hero->SaveProgress(TEXT("PatioSideGather")))return Finish(false,TEXT("screen-side"));
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_SIDE PASS visible=1 held=2 reed=5 gained=1 lateral=%.1f walk=%.1f"),Side,PetTravel);
            Phase=27;Photo(TEXT("SideGather"),LastP);
        }
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        return Finish(true,TEXT("patio-side-gather"));
    }

    bool CheckBadPickups()
    {
        const auto* Original=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        TArray<uint8> Before;
        if(!Original || !Hero->SaveProgress(TEXT("PickupGood")) ||
            !UGameplayStatics::LoadDataFromSlot(Before,TEXT("PickupGood"),0))return false;
        for(int32 I=0;I<22;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Original,GetTransientPackage());
            auto* Table=Bad->Facilities.FindByPredicate([&](const auto& R){return R.Id==CraftId;});
            auto* Worker=Bad->Creatures.FindByPredicate([&](const auto& R){return R.Id==PetId;});
            if(!Table || !Worker || Worker->CargoItems.FindRef(Fiber)!=1)return false;
            switch(I)
            {
                case 0: Table->CraftRevision=5;break;
                case 1: Table->CraftRevision=2;Table->CraftCollectorId.Invalidate();break;
                case 2: Table->CraftCollectorId=FarmerId;break;
                case 3: Table->CraftCollectorId.Invalidate();break;
                case 4: Table->CraftHelperId=FarmerId;Table->CraftReturnPostId=Post->PersistentId;break;
                case 5: Worker->PickupLimit=0;break;
                case 6: Worker->PickupLimit=3;break;
                case 7: Worker->PickupLimit=-1;break;
                case 8: Worker->PickupRecipe=NAME_None;break;
                case 9: Worker->PickupRecipe=TEXT("PlantingSeeds");break;
                case 10: Worker->FieldResourceId=Brush->PersistentId;break;
                case 11: Worker->FieldResourceId.Invalidate();break;
                case 12: Worker->DeliveryWorkshopId=FarmId;break;
                case 13: Worker->DeliveryCrateId=CrateId;break;
                case 14: Worker->CargoItems={{Material,1}};break;
                case 15: Worker->CargoItems={{Fiber,3}};break;
                case 16: Worker->CargoItems.Reset();Worker->bReturningCargo=true;break;
                case 17: Worker->PickupLimit=0;Worker->PickupRecipe=NAME_None;break;
                case 18: Worker->bResumeWorkAfterRest=true;break;
                case 19: Worker->Activity=ECreatureActivity::Rest;break;
                case 20: Bad->FormatVersion=38;break;
                case 21: {auto Extra=*Worker;Extra.Id=FGuid::NewGuid();Bad->Creatures.Add(Extra);break;}
            }
            TArray<uint8> After;
            if(!UGameplayStatics::SaveGameToSlot(Bad,TEXT("PickupBad"),0) || Hero->LoadProgress(TEXT("PickupBad")) ||
                !Craft.IsValid() || !Pet.IsValid() || !OnOrder() || !PickupLedger() ||
                !Hero->SaveProgress(TEXT("PickupAfter")) || !UGameplayStatics::LoadDataFromSlot(After,TEXT("PickupAfter"),0) || After!=Before)
            {UE_LOG(LogTemp,Error,TEXT("CF_PICKUP_BAD index=%d"),I);return false;}
        }
        for(int32 I=0;I<3;++I)
        {
            if(I==0)Pet->WorkSite=Farm.Get();
            if(I==1)Pet->CarriedSeeds=1;
            if(I==2)Craft->CraftRecipeId=TEXT("PlantingSeeds");
            const bool Blocked=!Hero->SaveProgress(TEXT("PickupGood")) && Hero->Feedback.Contains(TEXT("原存档未覆盖"));
            Pet->WorkSite=nullptr;
            Pet->CarriedSeeds=0;
            Craft->CraftRecipeId=TEXT("WeaveSupplies");
            TArray<uint8> After;
            if(!Blocked || !UGameplayStatics::LoadDataFromSlot(After,TEXT("PickupGood"),0) || After!=Before || !PickupLedger())return false;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_INVALID PASS read=22 write=3 unchanged=1"));
        return true;
    }

    bool ReloadPickup(const FString& Slot)
    {
        // 截图期间体力仍在恢复。回到较早的分支应和槽内快照比，不能拿读档前一帧当作基准。
        const auto* Snapshot=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        const auto* Worker=Snapshot?Snapshot->Creatures.FindByPredicate([&](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Grower=Snapshot?Snapshot->Creatures.FindByPredicate([&](const auto& R){return R.Id==FarmerId;}):nullptr;
        if(!Worker || !Grower || !Hero->LoadProgress(Slot) || !Bind() || !BindSupply() || Hero->HasDeliverySelection() ||
            !Worker->Transform.GetLocation().Equals(Pet->GetActorLocation(),.1) ||
            !Snapshot->PlayerTransform.GetLocation().Equals(Hero->GetActorLocation(),.1) ||
            !Grower->Transform.GetLocation().Equals(Farmer->GetActorLocation(),.1) ||
            Pet->Stamina!=Worker->Stamina || Pet->Nutrition!=Worker->Nutrition || Farmer->Nutrition!=Grower->Nutrition ||
            Worker->Activity!=Pet->Activity || Worker->bResumeWorkAfterRest!=Pet->bResumeWorkAfterRest)return false;
        LastP=Pet->GetActorLocation();LastH=Hero->GetActorLocation();LastFarmer=Farmer->GetActorLocation();
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        return true;
    }

    bool Released(int32 Held) const
    {
        return !Pet->Cargo->HasOrder() && !Pet->Cargo->IsPickup() && !Pet->GetFieldResource() &&
            !UCompanionCargoComponent::Collector(Craft.Get()) && !Pet->WorkSite && !Pet->bResumeWorkAfterRest &&
            Pet->Activity==ECreatureActivity::Follow && Pet->Cargo->Count()==Held && Pet->CargoInventory->Count(Fiber)==Held &&
            Hero->Inventory->Count(Fiber)==1-Held && Pet->Experience==FirstXP+1 && Reed->Remaining==6 && KeptOrder();
    }

    // 同起点另走一条路线：玩家自己采回一份，与伙伴实际携带的一份合用。
    int32 ByHand=0,InTable=0;
    bool MovedForSight=false,WalkingCorner=false;
    bool GapBooks()
    {
        auto Expected=Bag;
        if(ByHand)Expected.Add(Fiber,ByHand+Picked-Pet->Cargo->Count()-InTable);
        return Reed.IsValid() && Trough.IsValid() && Post.IsValid() && Supply.IsValid() && CheckPatio() &&
            OriginalHome() && CountMeals() && !Pet->Construction->GetSite() && !Pet->CarriedSeeds && !Pet->CarriedFood &&
            !Pet->GetCraftReturnPost() && !Farmer->Cargo->Count() && !Farmer->CarriedFood && !Farmer->CarriedSeeds &&
            Farmer->Experience==50 && !Farm->Crop->IsOccupied() && !Farm->StoredFood && Trough->StoredFood+Eaten==3 &&
            !Delivered && Supply->Remaining==4 && Brush->Remaining==22 && Craft->GetActorTransform().Equals(Connected(),.1) &&
            Hero->Inventory->GetStacks().OrderIndependentCompareEqual(Expected) && Reed->Remaining==7-Picked-ByHand &&
            Pet->Experience==FirstXP+Picked && Pet->CargoInventory->Count(Fiber)==Pet->Cargo->Count() &&
            Craft->CraftInventory->Count(Material)==1 && Craft->CraftInventory->Count(Fiber)==InTable &&
            !Craft->CraftInventory->Count(Food) && !Craft->CraftInventory->Count(Seeds) && !Craft->GetCraftHelper() &&
            Craft->CraftRecipeId==TEXT("WeaveSupplies") && Craft->bCraftUsesLocalStock && !Craft->CraftWork;
    }

    bool CancelAndOrder()
    {
        if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::C) ||
            !Hero->IsBackpackOpen() || !CFInputQA::ShiftPress(Hero,EKeys::Enter) ||
            !Craft->CraftRecipeId.IsNone() || Craft->bCraftUsesLocalStock || !Hero->Feedback.Contains(TEXT("已停采")) ||
            Pet->Cargo->IsPickup() || Pet->Cargo->HasOrder() || Pet->GetFieldResource() || Pet->bResumeWorkAfterRest ||
            Pet->Activity!=ECreatureActivity::Follow || Pet->CargoInventory->Count(Fiber)!=1 ||
            !CFInputQA::Press(Hero,EKeys::C) || Hero->IsBackpackOpen())return false;
        return QueueTableOrder(TEXT("WeaveSupplies")) && !UCompanionCargoComponent::Collector(Craft.Get()) && GapBooks();
    }

    bool DepositFiber()
    {
        if(!CFInputQA::Press(Hero,EKeys::C) || !Hero->IsBackpackOpen() || !CFInputQA::Press(Hero,EKeys::E) ||
            Hero->Storage->GetWorkshop()!=Craft.Get() || Hero->Storage->GetSelection()!=0)return false;
        for(int32 I=0;I<static_cast<int32>(Fiber);++I)
            if(!CFInputQA::Press(Hero,EKeys::Down))return false;
        if(Hero->Storage->GetSelection()!=static_cast<int32>(Fiber) || !CFInputQA::Press(Hero,EKeys::Enter) ||
            !CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen())return false;
        InTable=1;
        return OnOrder() && GapBooks() && !Hero->Inventory->Count(Fiber) &&
            Pet->Cargo->Status().Contains(Picked==1?TEXT("单趟备料 1/1"):TEXT("本趟带2份，只需交1份"));
    }

    bool TickGap(bool Cancel,bool Late)
    {
        if(!CheckMovement())return false;
        if(!One || LastTime-At>55)return Finish(false,TEXT("gap-time"));
        if(Late && Picked==1 && Reed->Remaining==4)
        {
            if(Phase!=23 || !OnOrder() || Pet->Cargo->Count()!=2 || !Reed->CanReach(Pet.Get(),220) ||
                Pet->Activity!=ECreatureActivity::Work || InTable!=0 || !ByHand)return Finish(false,TEXT("late-gather"));
            Picked=2;
        }
        const bool Dropped=!Cancel && Phase>=24 && Craft->CraftInventory->Count(Fiber)==2;
        if(Dropped && !LastDrop)
        {
            if(Pet->Activity!=ECreatureActivity::Follow || Pet->GetFieldResource() || Pet->WorkSite ||
                Pet->Cargo->Count()!=int32(Late) || Pet->Cargo->HasOrder() || Pet->GetDistanceTo(Craft.Get())>221 ||
                !Craft->ReadyCraftRecipe(Hero) || PetTravel<1500)return Finish(false,TEXT("gap-drop"));
            LastDrop=LastTime;InTable=2;
        }
        const bool Sent=Phase>=24 && (Cancel || LastDrop>0);
        if(!GapBooks() || (!Sent && (!OnOrder() || Pet->Cargo->Count()!=Picked)) ||
            (Sent && (Pet->Cargo->HasOrder() || Pet->GetFieldResource() || Pet->Activity!=ECreatureActivity::Follow ||
                Pet->Cargo->Count()!=int32((Cancel || Late) && Phase==24) || UCompanionCargoComponent::Collector(Craft.Get()))))
            return Finish(false,TEXT("gap-book"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Phase==7)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!ChooseWorker() || !CFInputQA::Press(Hero,EKeys::T) || !OnOrder() ||
                Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest)return Finish(false,TEXT("gap-rest"));
            return Plan(Reed->GetActorLocation()+FVector(-90,-200,40),18) || Finish(false,TEXT("gap-side"));
        }
        if(Phase==18 || (Phase>=20 && Phase<=22))
        {
            if(Phase==20 && !WalkingCorner && FVector::Dist2D(LastH,FVector(-700,540,40))<400)
            {
                if(!CFInputQA::Press(Hero,EKeys::LeftShift))return Finish(false,TEXT("gap-pace"));
                WalkingCorner=true;
            }
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("gap-walk"));}
            if(!R)return true;
            if(Phase==18)
            {
                Face(Reed->GetActorLocation());
                if(Hero->TraceResource()!=Reed.Get() || !Reed->CanReach(Hero,300))
                {
                    FHitResult Camera,Body;
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(PickupSight),false,Hero);
                    const auto Center=Reed->GetActorLocation();
                    World->LineTraceSingleByChannel(Camera,Hero->FirstPersonCamera->GetComponentLocation(),Center,ECC_Visibility,Query);
                    World->LineTraceSingleByChannel(Body,LastH,Center,ECC_Visibility,Query);
                    UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_BLOCK camera=%s body=%s distance=%.1f cooldown=%.3f stock=%d"),
                        *GetNameSafe(Camera.GetActor()),*GetNameSafe(Body.GetActor()),Hero->GetDistanceTo(Reed.Get()),
                        Reed->HarvestCooldown,Reed->Remaining);
                    if(MovedForSight || Reed->Remaining!=6 || Hero->Inventory->Count(Fiber))
                        return Finish(false,TEXT("gap-blocked"));
                    // 生物会移动，不能假设固定的南侧总是空的。只规划一次侧移；到达后重新核对双射线。
                    MovedForSight=true;
                    return StepBesideReed(18) || Finish(false,TEXT("gap-no-clear-side"));
                }
                if(!CFInputQA::Press(Hero,EKeys::M) || !CFInputQA::Release(Hero,EKeys::M) ||
                    Hero->Inventory->Count(Fiber)!=1)return Finish(false,TEXT("gap-gather"));
                ByHand=1;Phase=19;
                Photo(TEXT("HandFiber"),Reed->GetActorLocation());
                return true;
            }
            if(Phase==20)return Plan(FVector(-695,10,40),21) || Finish(false,TEXT("gap-corner"));
            if(Phase==21)return Plan(FVector(-258,10,40),22) || Finish(false,TEXT("gap-table"));
            Phase=23;Face(TableAim());
            if(HeroTravel<1700 || Hero->TraceFacility()!=Craft.Get() || Hero->GetDistanceTo(Craft.Get())>300 ||
                !CFInputQA::Press(Hero,EKeys::V) || Hero->GetDeliveryWorkshop()!=Craft.Get() ||
                !CFInputQA::Press(Hero,EKeys::E) || !Hero->Feedback.Contains(TEXT("保留单趟备料")) ||
                !OnOrder() || Pet->Cargo->IsReturning() || Pet->Activity!=ECreatureActivity::Rest)
                return Finish(false,TEXT("gap-protect"));
            Photo(TEXT("WaitingTrip"),TableAim());return true;
        }
        if(Phase==19)
        {
            // 回程的开阔段松开慢走键，接近转角再慢走；沿用实速和原逐帧位移检查。
            if(!Plan(FVector(-700,540,40),20) || !CFInputQA::Release(Hero,EKeys::LeftShift))
                return Finish(false,TEXT("gap-route"));
            return true;
        }
        if(Phase==23)
        {
            // 等第二份真正采完并向原台走出两米，再通过仓储面板缩小缺口。
            if(Late && (Picked!=2 || !Pet->Cargo->IsReturning() || PetTravel<200))return true;
            if(Late && Pet->GetDistanceTo(Craft.Get())<1000)return Finish(false,TEXT("late-road"));
            if(Cancel?!CancelAndOrder():!DepositFiber())return Finish(false,TEXT("gap-change"));
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_CHANGE PASS cancel=%d byHand=1 held=%d table=%d reed=%d walk=%.1f"),
                Cancel,Picked,InTable,Reed->Remaining,HeroTravel);
            Phase=24;Photo(Cancel?TEXT("NewOrder"):TEXT("OneLeft"),TableAim());return true;
        }
        if(!Sent || (!Cancel && LastTime-LastDrop<2) || Hero->GetDistanceTo(Pet.Get())>500)return true;
        if(Phase==24)
        {
            Phase=25;
            if(Late)
            {
                if(Photo(TEXT("SpareFiber"),LastP)){Phase=24;return true;}
                if(!Hero->SaveProgress(TEXT("PickupSpare")) || !ReloadPickup(TEXT("PickupSpare")) ||
                    !GapBooks() || Pet->Cargo->HasOrder() || Pet->Cargo->Count()!=1)return Finish(false,TEXT("late-spare"));
            }
            if(Cancel || Late)
            {
                Face(LastP);
                if(Hero->TraceCreature()!=Pet.Get() || !CFInputQA::Press(Hero,EKeys::Z) || Hero->Inventory->Count(Fiber)!=(Late?1:2) ||
                    Pet->Cargo->Count() || !GapBooks())return Finish(false,TEXT("gap-recover"));
            }
            Photo(Cancel?TEXT("BothBack"):TEXT("TwoHere"),TableAim());
            return true;
        }
        const FString Slot=Cancel?TEXT("PatioStopped"):Late?TEXT("PatioSpare"):TEXT("PatioShared");
        if(!Hero->SaveProgress(Slot) || !ReloadPickup(Slot) || !GapBooks() || Pet->Cargo->Count() || Pet->Cargo->HasOrder() ||
            Pet->GetFieldResource() || Pet->WorkSite || Pet->Activity!=ECreatureActivity::Follow || UCompanionCargoComponent::Collector(Craft.Get()) ||
            Hero->Inventory->Count(Fiber)!=(Cancel?2:int32(Late)) || (Craft->ReadyCraftRecipe(Hero)!=nullptr)==Cancel)
            return Finish(false,TEXT("gap-final"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_SHARED PASS cancel=%d table=%d bag=%d held=0 reed=%d xpGain=%d follow=1 saved=1 travel=%.1f"),
            Cancel,InTable,Hero->Inventory->Count(Fiber),Reed->Remaining,Picked,PetTravel);
        return Finish(true,Cancel?TEXT("patio-stopped"):Late?TEXT("patio-spare"):TEXT("patio-shared"));
    }

    bool WarnAtReed()
    {
        if(Hero->TraceCreature()!=Pet.Get() || Hero->TraceResource() || Reed->CanReach(Hero,300) ||
            Hero->GetDistanceTo(Reed.Get())>300)return false;
        FHitResult Body;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PickupView),false,Hero);
        if(!World->LineTraceSingleByChannel(Body,LastH,Reed->GetActorLocation(),ECC_Visibility,Query) ||
            Body.GetActor()!=Pet.Get())return false;
        // 每个按键都必须产生自己的提示，不能借用前一条反馈。
        for(int32 I=0;I<3;++I)
        {
            Hero->Feedback.Reset();
            if(!(I==0?CFInputQA::ShiftPress(Hero,EKeys::E):CFInputQA::Press(Hero,I==1?EKeys::E:EKeys::M)) ||
                (I==2 && !CFInputQA::Release(Hero,EKeys::M)) ||
                !Hero->Feedback.Contains(TEXT("备料伙伴")) || !Hero->Feedback.Contains(TEXT("侧移")) ||
                Hero->Gathering->IsGathering() || !OnOrder() || !PickupLedger() || Picked!=1 ||
                Farmer->WorkSite!=Farm.Get() || Farmer->Activity!=ECreatureActivity::Work ||
                Pet->Activity!=ECreatureActivity::Work || Hero->HasDeliverySelection())return false;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_VIEW PASS camera=worker body=worker keys=3 held=1 reed=6 farmer=1"));
        return true;
    }

    double SideWalk=0,FollowAt=0;
    bool TickPickupRules()
    {
        if(!CheckMovement())return false;
        const bool Sight=FParse::Param(FCommandLine::Get(),TEXT("CFPatioPickupSight"));
        if(!One || LastTime-At>12 || (!Sight && HeroTravel>20) || !OriginalHome() || !CheckPatio())
            return Finish(false,TEXT("rules-world"));
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Sight && Phase==7)
        {
            if(LastTime-At<.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(Reed->GetActorLocation());
            if(HeroTravel>20 || !WarnAtReed())return Finish(false,TEXT("rules-obstruction"));
            BeforeStep=LastH;Phase=70;Photo(TEXT("BlockedAim"),Reed->GetActorLocation());return true;
        }
        if(Phase==70)
        {
            if(!ChooseWorker() || !CFInputQA::Press(Hero,EKeys::T) || !CFInputQA::Press(Hero,EKeys::K) ||
                !OnOrder() || Pet->Activity!=ECreatureActivity::Rest || !StepBesideReed(71))
                return Finish(false,TEXT("rules-plan"));
            return true;
        }
        if(Phase==71)
        {
            if(!OnOrder() || !PickupLedger() || Picked!=1 || HeroTravel>340)return Finish(false,TEXT("rules-trip"));
            const int32 Result=Move();
            if(Result<0)return Finish(false,TEXT("rules-walk"));
            if(!Result)return true;
            Face(Reed->GetActorLocation());
            SideWalk=HeroTravel;
            if(FVector::Dist2D(LastH,BeforeStep)<90 || Hero->TraceResource()!=Reed.Get() || !Reed->CanReach(Hero,300))
            {
                FHitResult View,Body;
                FCollisionQueryParams Ray(SCENE_QUERY_STAT(SideSight),false,Hero);
                const auto Eye=Hero->FirstPersonCamera->GetComponentLocation();
                World->LineTraceSingleByChannel(View,Eye,Eye+Hero->FirstPersonCamera->GetForwardVector()*340,ECC_Visibility,Ray);
                World->LineTraceSingleByChannel(Body,LastH,Reed->GetActorLocation(),ECC_Visibility,Ray);
                UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_SIDE_BLOCK camera=%s body=%s impact=%s eye=%s step=%.1f"),
                    *GetNameSafe(View.GetActor()),*GetNameSafe(Body.GetActor()),*View.ImpactPoint.ToString(),*Eye.ToString(),SideWalk);
                return Finish(false,TEXT("rules-side"));
            }
            UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_VIEW_SIDE PASS camera=reed reach=1 held=1 reed=6 step=%.1f"),SideWalk);
            Phase=72;Photo(TEXT("ClearAim"),Reed->GetActorLocation());return true;
        }
        if(HeroTravel-SideWalk>20)return Finish(false,TEXT("rules-stationary"));
        if(Phase==7 || Phase==72)
        {
            if(LastTime-At<.5 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!PickupLedger() || !OnOrder() || !CheckBadPickups())return Finish(false,TEXT("rules-reject"));
            Face(Reed->GetActorLocation());
            if(Hero->TraceResource()!=Reed.Get())return Finish(false,TEXT("rules-sight"));
            if(!CFInputQA::ShiftPress(Hero,EKeys::E))return Finish(false,TEXT("rules-press"));
            if(!Hero->Feedback.Contains(TEXT("先用L")) || !OnOrder())return Finish(false,TEXT("rules-no-worker"));
            if(!ChooseWorker())return Finish(false,TEXT("rules-select"));
            Face(Reed->GetActorLocation());
            if(!CFInputQA::Press(Hero,EKeys::E) || !Hero->Feedback.Contains(TEXT("保留单趟备料")) ||
                !PickupLedger() || !OnOrder())return Finish(false,TEXT("rules-keep"));
            Phase=15;Photo(TEXT("KeepTrip"),LastP);return true;
        }
        if(Phase==15)
        {
            if(!CFInputQA::Press(Hero,EKeys::T) || Pet->Activity!=ECreatureActivity::Rest || !OnOrder() ||
                !Hero->SaveProgress(TEXT("PickupBreak")) || !ReloadPickup(TEXT("PickupBreak")) || !PickupLedger() ||
                Pet->Activity!=ECreatureActivity::Rest || !OnOrder() || Pet->Cargo->IsReturning())
                return Finish(false,TEXT("rules-rest"));
            Phase=16;Photo(TEXT("RestTrip"),LastP);return true;
        }
        if(Phase==16)
        {
            if(!ChooseWorker() || !CFInputQA::Press(Hero,EKeys::F) || !Released(1) || !CFInputQA::Press(Hero,EKeys::Z) ||
                !Released(0) || !CFInputQA::Press(Hero,EKeys::Z) || !Released(0))return Finish(false,TEXT("rules-recall"));
            // 同一份休息档直接取回，和先召回后取回的账必须一致。
            if(!Hero->SaveProgress(TEXT("PickupRecall")) || !ReloadPickup(TEXT("PickupBreak")) ||
                !OnOrder() || !PickupLedger() || !ChooseWorker() || !CFInputQA::Press(Hero,EKeys::Z) ||
                !Released(0))return Finish(false,TEXT("rules-recover"));
            Phase=17;FollowAt=LastTime;Photo(TEXT("TakeTrip"),LastP);return true;
        }
        Face(Reed->GetActorLocation());
        // Z 恢复跟随后，伙伴可能正从镜头前走向队形。只允许这位伙伴自然让开，
        // 玩家保持原地，在视线恢复前不发送任何派工按键。
        if(!Released(0) || LastTime-FollowAt>3)return Finish(false,TEXT("rules-follow"));
        if(Hero->TraceCreature()==Pet.Get())
        {
            if(Phase==17)UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_REAIM worker=1 pet=%s hero=%s"),*LastP.ToString(),*LastH.ToString());
            Phase=73;return true;
        }
        if(Hero->TraceResource()!=Reed.Get())return Finish(false,TEXT("rules-aim-again"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_REAIM PASS visible=1 crossed=%d seconds=%.3f hero=%.1f"),Phase==73,LastTime-FollowAt,HeroTravel-SideWalk);
        if(!CFInputQA::ShiftPress(Hero,EKeys::E) || !Hero->Feedback.Contains(TEXT("请先在自建制作台")) || !Released(0) ||
            !CFInputQA::Press(Hero,EKeys::E) || Pet->GetFieldResource()!=Reed.Get() || Pet->Cargo->HasOrder() ||
            Pet->Activity!=ECreatureActivity::Work || !CFInputQA::Press(Hero,EKeys::F) || !Released(0) ||
            !Hero->SaveProgress(TEXT("PatioRetrieved")) || !ReloadPickup(TEXT("PatioRetrieved")) ||
            !Released(0) || !OriginalHome() || Farmer->WorkSite!=Farm.Get() || Farmer->Experience!=50)
            return Finish(false,TEXT("rules-regular"));
        UE_LOG(LogTemp,Display,TEXT("CF_PICKUP_RULES PASS protected=1 rest=1 recall=1 recover=1 duplicate=0 regular=1 bag=1 held=0 reed=6"));
        return Finish(true,TEXT("patio-retrieved"));
    }
};
