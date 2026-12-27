// 从侧院收粮后独立读入。正常流程只用玩家操作；损坏档与中断核验单独运行。
struct FPatioAssist : FPatioProduction
{
    TWeakObjectPtr<AResourceNode> Reed;
    bool Assist=false, ResumeAssist=false, Rules=false, Resting=false;
    int32 InitialReed=0;
    bool Gathered=false, Made=false, Taken=false, RiverStart=false, SawOcclusion=false;
    float WorkBefore=0;
    double NextAssistTrace=0;

    bool InitAssist()
    {
        ResumeAssist=FParse::Param(FCommandLine::Get(),TEXT("CFPatioAssistResume"));
        Rules=FParse::Param(FCommandLine::Get(),TEXT("CFPatioAssistRules"));
        Resting=FParse::Param(FCommandLine::Get(),TEXT("CFPatioAssistRest"));
        RiverStart=FParse::Param(FCommandLine::Get(),TEXT("CFPatioAssistBank"));
        for(TActorIterator<AResourceNode> It(World);It;++It)
            if(It->PersistentId==FGuid(0xCF170000,0,0,8) && It->Definition && It->Definition->OutputItem==Fiber)Reed=*It;
        if(!Reed.IsValid() || !BindFoodOrder() || !OldBench.Equals(Connected(),.1) || Supply->Remaining!=4 ||
           InitialFood!=(ResumeAssist?0:1) || Hero->Inventory->Count(Fiber)!=0 ||
           Pet->Experience!=27 || Farmer->Experience!=47 || Trough->StoredFood || Farm->StoredFood || Farm->Crop->IsOccupied() ||
           !Post->GetActorLocation().Equals(FVector(0,-900,-15),.1) || Pet->CarriedFood || Pet->CarriedSeeds ||
           Hero->Inventory->Count(Seeds) || Craft->CraftInventory->Count(Seeds) || Craft->CraftInventory->Count(Food)!=(ResumeAssist?1:0) ||
           Craft->CraftInventory->Count(Fiber)!=(ResumeAssist?1:0) || Pet->Cargo->Count())return Finish(false,TEXT("assist-origin"));
        Gathered=ResumeAssist;
        InitialReed=Reed->Remaining+(Gathered?1:0);
        WorkBefore=Craft->CraftWork;
        if(ResumeAssist)
        {
            if(Craft->GetCraftHelper()!=Pet.Get() || Pet->GetCraftReturnPost()!=Post.Get() || Pet->WorkSite!=Craft.Get() ||
               !Craft->bCraftUsesLocalStock || Craft->CraftRecipeId!=TEXT("PlantingSeeds") || WorkBefore<2 || WorkBefore>=8 ||
               (Resting?(Pet->Activity!=ECreatureActivity::Rest || !Pet->bResumeWorkAfterRest):Pet->Activity!=ECreatureActivity::Work))
                return Finish(false,TEXT("assist-identity"));
            Phase=10;
        }
        else if(InitialReed<=1 || Craft->GetCraftHelper() || Pet->GetCraftReturnPost() || Pet->WorkSite!=Post.Get() ||
            Pet->Activity!=ECreatureActivity::Work || !Craft->CraftRecipeId.IsNone() || WorkBefore!=0)
            return Finish(false,TEXT("assist-old-save"));
        if (RiverStart)
        {
            if (ResumeAssist || Hero->GetDistanceTo(Reed.Get())>300) return Finish(false,TEXT("assist-bank-origin"));
            Phase=21;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_SOURCE PASS resume=%d rest=%d rules=%d helper=%s post=%s reed=%d work=%.3f xp=27"),
               ResumeAssist,Resting,Rules,*PetId.ToString(),*Post->PersistentId.ToString(),InitialReed,WorkBefore);
        return true;
    }

    bool VerifyStock() const
    {
        const int32 FiberBag=Hero->Inventory->Count(Fiber), FiberTable=Craft->CraftInventory->Count(Fiber);
        const int32 Meals=Hero->Inventory->Count(Food)+Craft->CraftInventory->Count(Food);
        const int32 TotalSeeds=Craft->CraftInventory->Count(Seeds)+Pet->CarriedSeeds+Farm->Crop->Seeds+(Farm->Crop->bPlanted?1:0);
        const int32 Used=InitialReed-Reed->Remaining;
        const bool Done=Craft->CraftRecipeId.IsNone() && (Pet->Experience==28);
        return Used>=0 && Used<=1 && (!Gathered || Used==1) && FiberBag+FiberTable+(Done?1:0)==Used &&
            Meals==(Done?0:1) && Pet->Experience==(Done?28:27) && Farmer->Experience==47 && TotalSeeds==(Done?3:0) &&
            !Hero->Inventory->Count(Seeds) && !Hero->Inventory->Count(Material) && !Crate->StorageInventory->Count(Material) &&
            !Pet->CarriedFood && !Pet->Cargo->Count() && !Trough->StoredFood && !Farm->StoredFood &&
            !Farmer->CarriedSeeds && !Farmer->CarriedFood && Supply->Remaining==4 &&
            Craft->GetActorTransform().Equals(Connected(),.1);
    }

    bool LoadBench()
    {
        if(!QueueSeeds() || !Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()))return Finish(false,TEXT("assist-queue"));
        if(!CFInputQA::ShiftPress(Hero,EKeys::E) || Pet->WorkSite!=Post.Get() || Pet->GetCraftReturnPost() ||
           !Hero->Feedback.Contains(TEXT("原料")))return Finish(false,TEXT("assist-short"));
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_SHORT PASS unchanged=1"));
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
            Hero->Storage->GetWorkshop()!=Craft.Get())return Finish(false,TEXT("assist-open"));
        for(int32 I=1;I<=static_cast<int32>(Fiber);++I)
        {
            if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("assist-item"));
            if((I==static_cast<int32>(Food) || I==static_cast<int32>(Fiber)) &&
                !CFInputQA::Press(Hero,EKeys::Enter))return Finish(false,TEXT("assist-deposit"));
        }
        if(!CFInputQA::Press(Hero,EKeys::E) || Hero->Storage->IsOpen() || Craft->CraftInventory->Count(Food)!=1 ||
           Craft->CraftInventory->Count(Fiber)!=1 || !VerifyStock())return Finish(false,TEXT("assist-stock"));
        Phase=7;
        Photo(TEXT("HelpReady"),Craft->GetActorLocation()+FVector(0,0,25));
        return true;
    }

    bool GatherAtBank()
    {
        Face(Reed->GetActorLocation());
        if (Hero->TraceResource()!=Reed.Get() || !Reed->CanReach(Hero,300))
        {
            FHitResult EyeHit,HandHit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(AssistFiberSight),false,Hero);
            const FVector Eye=Hero->FirstPersonCamera->GetComponentLocation();
            World->LineTraceSingleByChannel(EyeHit,Eye,Eye+Hero->FirstPersonCamera->GetForwardVector()*340,ECC_Visibility,Params);
            World->LineTraceSingleByChannel(HandHit,Hero->GetActorLocation(),Reed->GetActorLocation(),ECC_Visibility,Params);
            auto* Blocker=Cast<ACreatureCharacter>(EyeHit.GetActor()!=Reed.Get()?EyeHit.GetActor():HandHit.GetActor());
            if (!SawOcclusion)
                UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_SIGHT eye=%s hand=%s creature=%s distance=%.2f"),
                    *GetNameSafe(EyeHit.GetActor()),*GetNameSafe(HandHit.GetActor()),Blocker?*Blocker->GetCreatureName():TEXT("none"),Hero->GetDistanceTo(Reed.Get()));
            SawOcclusion=true;
            // 在生物通过时不按 M。只在准星与采集射线都已畅通时按一次，障碍不动即失败。
            if (!Blocker || LastTime-At>6 || Reed->Remaining!=InitialReed)
                return Finish(false,TEXT("assist-sight-blocked"));
            return true;
        }
        if (RiverStart && !SawOcclusion) return Finish(false,TEXT("assist-bank-unconfirmed"));
        if (!CFInputQA::Press(Hero,EKeys::M) || !Hero->Gathering->IsGathering())
            return Finish(false,TEXT("reed-hold"));
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_SIGHT PASS blocked=%d wait=%.3f press=1"),SawOcclusion,LastTime-At);
        Phase=3;At=LastTime;
        return true;
    }

    bool TickAssist()
    {
        if(!CheckMovement())return false;
        if(!Post.IsValid() || !Trough.IsValid() || !Reed.IsValid() || !Supply.IsValid() ||
            !CheckPatio() || !VerifyStock()){TraceProduction();return Finish(false,TEXT("assist-ledger"));}
        if(LastTime>=NextAssistTrace){ NextAssistTrace=LastTime+4;TraceProduction(); }
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            return Plan(FVector(-450,-400,40),1) || Finish(false,TEXT("assist-door"));
        }
        if(Phase==21)return GatherAtBank();
        if(Phase==1 || Phase==2 || Phase==4 || Phase==5 || Phase==6)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("assist-walk"));}
            if(R==0)return true;
            if(Phase==1)return Plan(Reed->GetActorLocation()+FVector(150,-160,40),2) || Finish(false,TEXT("reed-path"));
            if(Phase==2)
            {
                Phase=21;At=LastTime;
                return GatherAtBank();
            }
            if(Phase==4)
            {
                if(!ChooseWorker() || !Pet->IsWaitingAtTransport())return Finish(false,TEXT("assist-select"));
                UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_SELECT PASS idle=1 at=%s"),*LastP.ToString());
                return Plan(FVector(455,-1040,40),5) || Finish(false,TEXT("assist-around"));
            }
            if(Phase==5)return Plan(FVector(250,30,40),6) || Finish(false,TEXT("assist-bench"));
            return LoadBench();
        }
        if(Phase==3)
        {
            Face(Reed->GetActorLocation());
            if(!Hero->Inventory->Count(Fiber))
            {
                if(!Hero->Gathering->IsGathering() || LastTime-At>12)return Finish(false,TEXT("reed-stop"));
                return true;
            }
            if(!Gathered)
            {
                if(!CFInputQA::Release(Hero,EKeys::M) || Hero->Inventory->Count(Fiber)!=1)return Finish(false,TEXT("reed-release"));
                Gathered=true;
                UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_REED PASS gathered=1 remaining=%d"),Reed->Remaining);
                if(Photo(TEXT("Reed"),Reed->GetActorLocation()))return true;
            }
            return Plan(FVector(-590,-750,40),4) || Finish(false,TEXT("assist-post"));
        }

        const FVector Aim=Craft->GetActorLocation()+FVector(0,0,25);
        if(Phase==7)
        {
            Face(Aim);
            if(Hero->TraceFacility()!=Craft.Get())return Finish(false,TEXT("assist-aim"));
            Shift(true);
            Phase=71;
            return true;
        }
        if(Phase==71)
        {
            auto* Controller=CastChecked<APlayerController>(Hero->GetController());
            if(!Controller->IsInputKeyDown(EKeys::RightShift))return Finish(false,TEXT("assist-modifier"));
            Controller->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,EKeys::E,IE_Pressed,1.f,false,FPlatformTime::Cycles64()));
            Phase=72;
            return true;
        }
        if(Phase==72)
        {
            CastChecked<APlayerController>(Hero->GetController())->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,EKeys::E,IE_Released,0.f,false,FPlatformTime::Cycles64()));
            Shift(false);
            if(Pet->WorkSite!=Craft.Get() || Craft->GetCraftHelper()!=Pet.Get() || Pet->GetCraftReturnPost()!=Post.Get() ||
                Pet->Activity!=ECreatureActivity::Work || !Hero->Feedback.Contains(TEXT("帮工一单")))
                return Finish(false,TEXT("assist-order"));
            UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_ORDER PASS shift=1 single=1 food=1 fiber=1"));
            Phase=8;At=LastTime;
            Photo(TEXT("HelpOrder"),Aim);
            return true;
        }
        if(Phase==8)
        {
            if(LastTime-At>55 || Pet->GetCraftReturnPost()!=Post.Get() || Pet->WorkSite!=Craft.Get() ||
               Craft->CraftRecipeId!=TEXT("PlantingSeeds"))return Finish(false,TEXT("assist-before"));
            if(Craft->CraftWork<2)return true;
            if(Photo(TEXT("Helping"),Aim))return true;
            if(Craft->CraftWork>=8 || HeroTravel<(RiverStart?3000:4500) || PetTravel<580 ||
               !HouseMatches(HomeLayout::Collect(World),0) || !Hero->SaveProgress(TEXT("PatioHelping")))
                return Finish(false,TEXT("assist-save"));
            UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_WORK PASS xp=27 work=%.3f travel=%.1f/%.1f"),Craft->CraftWork,HeroTravel,PetTravel);
            return Finish(true,TEXT("patio-helping"));
        }
        if(Rules)return CheckAssistRules();
        if(Phase==10)
        {
            if(LastTime-At>75)return Finish(false,TEXT("assist-delivery-time"));
            if(!Craft->CraftRecipeId.IsNone())
            {
                if(Pet->GetCraftReturnPost()!=Post.Get() || Pet->WorkSite!=Craft.Get() ||
                    Craft->CraftWork<WorkBefore || Craft->CraftWork>=8 || Pet->Experience!=27)
                    return Finish(false,TEXT("assist-resume-work"));
                if(Resting && Pet->bResumeWorkAfterRest)Photo(TEXT("HelpRest"),Aim);
                WorkBefore=Craft->CraftWork;
                return true;
            }
            if(Pet->GetCraftReturnPost() || Pet->WorkSite!=Post.Get() || Pet->Experience!=28 || Craft->CraftWork!=0 ||
                Craft->bCraftUsesLocalStock || Pet->Activity!=ECreatureActivity::Work)
                return Finish(false,TEXT("assist-return-state"));

            if(!Made)
            {
                if(Craft->CraftInventory->Count(Seeds)!=3 || Pet->CarriedSeeds || WorkBefore<2 ||
                   Craft->CraftInventory->Count(Fiber) || Craft->CraftInventory->Count(Food))
                    return Finish(false,TEXT("assist-made"));
                Made=true;
                UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_RETURN PASS xp=28 seeds=3 post=%s manual=0"),*Post->PersistentId.ToString());
                Photo(TEXT("HelpComplete"),Aim);
                return true;
            }
            if(!Taken)
            {
                if(!Pet->CarriedSeeds)return true;
                if(Pet->CarriedSeeds!=3 || Craft->CraftInventory->Count(Seeds))return Finish(false,TEXT("assist-take"));
                Taken=true;
                UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_CARRY PASS seeds=3 stock=0"));
                Photo(TEXT("HelpCarry"),Pet->GetActorLocation());
                return true;
            }
            if(Pet->CarriedSeeds || Farm->Crop->GrowthWork<=0)return true;
            if(!Farm->Crop->bPlanted || Farm->Crop->Seeds!=2 || HeroTravel>1 || PetTravel<420 ||
                !HouseMatches(HomeLayout::Collect(World),0) || !Hero->SaveProgress(TEXT("PatioHelpDone")))
                return Finish(false,TEXT("assist-growth"));
            UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_GROW PASS reserved=2 planted=1 work=%.3f travel=%.1f/%.1f"),Farm->Crop->GrowthWork,HeroTravel,PetTravel);
            return Finish(true,TEXT("patio-help-done"));
        }
        return Finish(false,TEXT("assist-phase"));
    }

    bool RejectBadReliefs()
    {
        const auto* Original=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        if (!Original || !Hero->SaveProgress(TEXT("HelpUnchanged")))return false;
        TArray<uint8> Before;
        if(!UGameplayStatics::LoadDataFromSlot(Before,TEXT("HelpUnchanged"),0))return false;
        for(int32 I=0;I<14;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Original,GetTransientPackage());
            auto* Bench=Bad->Facilities.FindByPredicate([&](const auto& R){return R.Id==CraftId;});
            auto* Worker=Bad->Creatures.FindByPredicate([&](const auto& R){return R.Id==PetId;});
            auto* Peer=Bad->Creatures.FindByPredicate([&](const auto& R){return R.Id==FarmerId;});
            if(!Bench || !Worker || !Peer || Bench->CraftRevision!=3 || Bench->CraftReturnPostId!=Post->PersistentId)return false;
            switch(I)
            {
                case 0: Bench->CraftReturnPostId.Invalidate();break;
                case 1: Bench->CraftReturnPostId=FarmId;break;
                case 2: Bench->CraftHelperId=FarmerId;break;
                case 3: Bench->CraftHelperId=FGuid::NewGuid();break;
                case 4: Bench->CraftRevision=2;break;
                case 5: Bench->CraftRevision=4;break;
                case 6: Worker->bOwned=false;break;
                case 7: Worker->Activity=ECreatureActivity::Follow;break;
                case 8: Worker->CarriedSeeds=1;break;
                case 9: Worker->FieldResourceId=Reed->PersistentId;break;
                case 10: Peer->WorkSiteId=CraftId;break;
                case 11: Bad->FormatVersion=38;break;
                case 12: Bench->CraftRecipe=NAME_None;break;
                case 13: Bench->Transform.AddToTranslation(FVector(0,200,0));break;
            }
            TArray<uint8> After;
            if(!UGameplayStatics::SaveGameToSlot(Bad,TEXT("HelpBad"),0) || Hero->LoadProgress(TEXT("HelpBad")) ||
               !Craft.IsValid() || !Pet.IsValid() || !Post.IsValid() || Craft->GetCraftHelper()!=Pet.Get() ||
               Pet->GetCraftReturnPost()!=Post.Get() || !Hero->SaveProgress(TEXT("HelpAfter")) ||
               !UGameplayStatics::LoadDataFromSlot(After,TEXT("HelpAfter"),0) || Before!=After)
            {UE_LOG(LogTemp,Error,TEXT("CF_ASSIST_BAD index=%d"),I);return false;}
        }

        // 写入也必须拒绝会导致下次读档失败的组合，不能覆盖已有的好档。
        Pet->CarriedSeeds=1;
        const bool Refused=!Hero->SaveProgress(TEXT("HelpUnchanged"));
        Pet->CarriedSeeds=0;
        TArray<uint8> Protected;
        return Refused && UGameplayStatics::LoadDataFromSlot(Protected,TEXT("HelpUnchanged"),0) && Before==Protected;
    }

    bool ReloadForRule()
    {
        if(!Hero->LoadProgress(TEXT("FrontierSlot")) || !Bind() || !BindFoodOrder())return false;
        for(TActorIterator<AResourceNode> It(World);It;++It)
            if(It->PersistentId==FGuid(0xCF170000,0,0,8))Reed=*It;
        return Reed.IsValid() && Pet->WorkSite==Craft.Get() && Pet->GetCraftReturnPost()==Post.Get() &&
            Craft->GetCraftHelper()==Pet.Get() && Craft->CraftWork==WorkBefore && VerifyStock();
    }

    bool CheckAssistRules()
    {
        if(Phase==11)
        {
            if(Pet->WorkSite!=Post.Get() || Pet->GetCraftReturnPost() || Craft->CraftWork!=WorkBefore ||
               Craft->CraftRecipeId!=TEXT("PlantingSeeds") || Hero->Inventory->Count(Food)!=1 ||
               Craft->CraftInventory->Count(Fiber)!=1 || !HouseMatches(HomeLayout::Collect(World),0))
                return Finish(false,TEXT("assist-withdraw-release"));
            UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_RELEASE PASS withdrawn=1 returned=1 order=1"));
            return Finish(true,TEXT("patio-help-rules"));
        }
        if(!RejectBadReliefs())return Finish(false,TEXT("assist-reject"));
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_REJECT PASS bad=14 unchanged=1 protected=1"));
        const FVector Aim=Craft->GetActorLocation()+FVector(0,0,25);
        Face(Aim);
        if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::ShiftPress(Hero,EKeys::E) ||
           !Hero->Feedback.Contains(TEXT("单选")) || !CFInputQA::Press(Hero,EKeys::E) ||
           !Hero->Feedback.Contains(TEXT("正在帮工")) || Farmer->WorkSite!=Farm.Get() ||
           !CFInputQA::Press(Hero,EKeys::B) || !CFInputQA::Press(Hero,EKeys::Insert) ||
           !Hero->Building->IsRelocating())return Finish(false,TEXT("assist-exclusive"));
        FString Reason;
        auto Shifted=Connected();
        Shifted.AddToTranslation(FVector(0,200,0));
        if(Hero->Building->ValidatePlacement(Shifted,Reason) || !Reason.Contains(TEXT("帮工")) ||
           !CFInputQA::Press(Hero,EKeys::B) || Hero->Building->IsActive())return Finish(false,TEXT("assist-range"));

        if(!ChooseWorker() || !CFInputQA::Press(Hero,EKeys::T) || !Pet->bResumeWorkAfterRest ||
           Pet->Activity!=ECreatureActivity::Rest || Pet->GetCraftReturnPost()!=Post.Get() ||
           !Hero->SaveProgress(TEXT("PatioHelpRest")))return Finish(false,TEXT("assist-rest"));
        Face(Aim);
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::ShiftPress(Hero,EKeys::Enter) ||
            !CFInputQA::Press(Hero,EKeys::C) || !Craft->CraftRecipeId.IsNone() || !Pet->bResumeWorkAfterRest ||
            Pet->GetCraftReturnPost() || Pet->WorkSite!=Post.Get() || !VerifyStock())
            return Finish(false,TEXT("assist-cancel"));
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_CANCEL PASS rest=1 returned=1 exclusive=1 range=1"));
        if(!ReloadForRule() || !ChooseWorker() || !CFInputQA::Press(Hero,EKeys::F) ||
            Pet->WorkSite || Pet->GetCraftReturnPost() || Pet->Activity!=ECreatureActivity::Follow ||
            Craft->CraftWork!=WorkBefore || !VerifyStock())return Finish(false,TEXT("assist-recall"));
        Face(Aim);
        if(!CFInputQA::Press(Hero,EKeys::E) || Pet->WorkSite!=Craft.Get() || Pet->GetCraftReturnPost() ||
            Pet->Activity!=ECreatureActivity::Work || Craft->CraftWork!=WorkBefore || !VerifyStock())
            return Finish(false,TEXT("assist-manual"));
        if(!ReloadForRule() || !ChooseWorker())return Finish(false,TEXT("assist-read-override"));
        Face(Reed->GetActorLocation());
        if(!Pet->AssignFieldResource(Reed.Get()) || Pet->GetCraftReturnPost() || Pet->WorkSite ||
           Pet->GetFieldResource()!=Reed.Get() || Craft->CraftWork!=WorkBefore || !VerifyStock())
            return Finish(false,TEXT("assist-override"));
        UE_LOG(LogTemp,Display,TEXT("CF_ASSIST_OVERRIDE PASS recall=1 ordinary=1 resource=1"));
        if(!ReloadForRule())return Finish(false,TEXT("assist-read-release"));
        Face(Aim);
        if(!CFInputQA::Press(Hero,EKeys::C) || !CFInputQA::Press(Hero,EKeys::E) ||
           Hero->Storage->GetWorkshop()!=Craft.Get())return Finish(false,TEXT("assist-withdraw"));
        for(int32 I=0;I<static_cast<int32>(Food);++I)
            if(!CFInputQA::Press(Hero,EKeys::Down))return Finish(false,TEXT("assist-choose-food"));
        if(!CFInputQA::Press(Hero,EKeys::BackSpace) || !CFInputQA::Press(Hero,EKeys::E) ||
            Hero->Inventory->Count(Food)!=1 || !VerifyStock())return Finish(false,TEXT("assist-take-food"));
        Phase=11;
        return true;
    }
};
