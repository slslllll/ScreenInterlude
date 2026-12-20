int selfTest() {
 int failures=0;
 auto check=[&](bool x){if(!x)++failures;};
 SYSTEMTIME beforeCheck{2026,11,0,29,9,59,59,999};
 SYSTEMTIME atCheck=beforeCheck;
 atCheck.wHour=updates::dailyCheckHour;
 atCheck.wMinute=atCheck.wSecond=atCheck.wMilliseconds=0;
 constexpr DWORD today=20261129;
 check(updates::targetDay(beforeCheck,0,0)==today&&!updates::checkDue(beforeCheck,today));
 check(updates::checkDue(atCheck,today)&&updates::checkDue(beforeCheck,20261128));
 check(updates::targetDay(atCheck,today,today)==20261130&&!updates::checkDue(atCheck,20261130));
 check(updates::targetDay(atCheck,today,0)==today&&updates::checkDue(atCheck,today));
 check(updates::followingDay(SYSTEMTIME{2026,12,0,31})==20270101);
 check(updates::followingDay(SYSTEMTIME{2028,2,0,28})==20280229);
 updates::Version tag{};
 check(updates::parseTag(updates::releaseTag(R"({"body":"mentions \"tag_name\"",
  "assets":[{"tag_name":"v9.9.9"}],"tag_name" : "v0.1.100"})"),tag));
 const auto release=updates::parseRelease(R"({"tag_name":"v0.1.80","assets":[{"state":"uploaded","name":"ScreenInterlude-Windows-x64.exe","digest":"sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})");
 check(release.status==updates::Status::Found&&release.version==updates::Version{0,1,80,0}&&
  std::string_view(release.tag)=="v0.1.80"&&updates::verifySha256("abc",updates::sha256Bytes(release.digest)));
 auto missing=updates::parseRelease(R"({"tag_name":"v0.1.80","assets":[]})");
 check(missing.status==updates::Status::Found&&updates::downloadUpdate(L"",missing)==updates::Download::MissingAssets);
 auto invalid=release;
 invalid.digest[7]='!';
 check(updates::downloadUpdate(L"",invalid)==updates::Download::Failed);
 check(tag==updates::Version{0,1,100,0}&&tag>updates::Version{0,1,72,0});
 check(updates::parseTag("0.1.72",tag)&&tag==updates::Version{0,1,72,0});
 check(!updates::parseTag("v0.1.72-beta",tag)&&!updates::parseTag("v0.1.65536",tag));
 check(formatVersionMessage(Text::UpToDate,{0,1,75,0})==L"Your current version 0.1.75 is up to date.");
 check(formatVersionMessage(Text::NewVersionAvailable,{0,1,76,0})==L"Version 0.1.76 is available. Update now?");
 check(updates::releaseTag(R"({"assets":[{"tag_name":"v9.9.9"}]})").empty());
 const auto updateAsset=updates::uploadedAsset(R"({"assets":[
  {"name":"ScreenInterlude-Windows-x64.exe","state":"starter","digest":null},
  {"name":"ScreenInterlude-0.1.76-Windows-x64.zip","state":"uploaded","digest":"sha256:unrelated"},
  {"label":"A {\"label\"}","name":"ScreenInterlude-Windows-x64.exe","state":"uploaded",
   "digest":"sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})",updates::updateAssetName);
 const auto digest=updates::sha256Bytes(updates::jsonTextMember(updateAsset,"digest"));
 check(digest.size()==updates::sha256Size&&updates::verifySha256("abc",digest));
 check(!updates::verifySha256("abcd",digest)&&updates::sha256Bytes("sha256:short").empty());
 check(updates::uploadedAsset(R"({"assets":[{"name":"ScreenInterlude-Windows-x64.exe","state":"starter"}]})",
  updates::updateAssetName).empty());
 check(languageForWindowsUI(0x0804)==Language::SimplifiedChinese);
 check(languageForWindowsUI(0x1004)==Language::SimplifiedChinese);
 check(languageForWindowsUI(0x0404)==Language::English);
 check(languageForWindowsUI(0x040c)==Language::English);
 check(languageForWindowsUI(0x0411)==Language::English);
 check(appCaption(Text::Settings)==L"Screen Interlude Settings");
 check(previewCountdown(61000)==L"Break in 1 min 1 sec");
 check(healthText()==L"Health: No breaks recorded");
 wchar_t rangeMessage[256]{};
 swprintf(rangeMessage,256,tr(Text::CheckRange),tr(Text::WorkMinutes),fields[0].min,fields[0].max);
 check(wcscmp(rangeMessage,L"For “Break interval (min)”, enter a whole number from 2 to 240.")==0);
 check(wcscmp(tr(Text::DelayFullscreen),L"Auto-delay breaks in full screen")==0);
 check(wcscmp(tr(Text::TestMissedNotice),L"Test missed break reminder")==0);
 check(wcscmp(tr(Text::MissedBreakNotice),L"Show a reminder after a missed break")==0);
 Config titleOptions;
 titleOptions.language=Language::SimplifiedChinese;
 titleOptions.maxDelay=37;
 noticeKind=NoticeKind::Deferred;
 check(toastTitle(titleOptions)==L"休息已延后（最多37分钟）");
 noticeKind=NoticeKind::DeferredTest;
 check(toastTitle(titleOptions)==L"休息已延后（最多37分钟）（测试）");
 noticeKind=NoticeKind::Missed;
 toastMissedCount=2;
 check(toastTitle(titleOptions)==L"已连续 2 次未休息");
 noticeKind=NoticeKind::MissedTest;
 check(toastTitle(titleOptions)==L"已连续 1 次未休息（测试）");
 noticeKind=NoticeKind::Regular;
 cfg.language=Language::SimplifiedChinese;
 check(wcscmp(tr(Text::TestMissedNotice),L"测试未休息提示")==0);
 check(wcscmp(tr(Text::MissedBreakNotice),L"未休息提示")==0);
 swprintf(rangeMessage,256,tr(Text::CheckRange),tr(Text::WorkMinutes),fields[0].min,fields[0].max);
 check(wcscmp(rangeMessage,L"「休息间隔（分钟）」请输入 2 至 240 的整数。")==0);
 locked=true;
 trayTip();
 check(lastTrayTip==L"屏间片刻\n已暂停");
 locked=false;
 check(progress(500,2000)==0.25);
 for(const Fade fade:{Fade{10000,80},Fade{30000,80},Fade{2000,80,0.73,false}}) {
  ULONGLONG current=0;
  unsigned frames=0;
  while(current<ULONGLONG(fade.duration)) {
   double shown=fade.fraction(current);
   ULONGLONG next=nextFadeFrame(current,fade,shown);
   if(next<=current||next>ULONGLONG(fade.duration)){++failures;break;}
   double following=fade.fraction(next);
   check(next==ULONGLONG(fade.duration)||alpha(following)!=alpha(shown)||
    backgroundAlpha(following,fade.opacity)!=backgroundAlpha(shown,fade.opacity));
   current=next;
   ++frames;
  }
  check(frames<UINT(fade.duration)*60/1000);
 }
 check(restTickDelay(5000,5)==1000&&restTickDelay(5030,5)==970);
 check(restTickDelay(5999,5)==1&&restTickDelay(6031,5)==1&&restTickDelay(6031,6)==969);
 check(progress(0,0)==1);check(progress(9000,1000)==1);
 check(!passedMouseDistance({0,0},{59,79},100,96)&&!passedMouseDistance({0,0},{60,80},100,96));
 check(passedMouseDistance({0,0},{60,81},100,96));
 check(!passedMouseDistance({0,0},{150,0},100,144)&&passedMouseDistance({0,0},{151,0},100,144));
 wchar_t clock[64];
 formatRestClock(clock,90,60);
 check(wcscmp(clock,L"01:30  /  01:00")==0);
 formatRestClock(clock,7201,3600);
 check(wcscmp(clock,L"120:01  /  60:00")==0);
 check(ease(0)==0&&ease(1)==1&&ease(0.5)==0.5);
 check(previewCountdown(0)==L"即将开始休息");
 check(previewCountdown(59999)==L"1 分钟后休息");
 check(previewCountdown(61000)==L"1 分钟 1 秒后休息");
 check(previewCountdown(12000)==L"12 秒后休息");
 check(previewLeadMs()==60000);
 advancePrompt();
 check(wcscmp(breakPrompt(),L"起来站一站")==0);
 advancePrompt();
 check(wcscmp(breakPrompt(),L"喝几口水吧")==0);
 for(size_t i=0;i<promptCount-1;++i)advancePrompt();
 check(wcscmp(breakPrompt(),L"起来站一站")==0);
 check(healthColor(59)==RGB(236,96,96)&&healthColor(60)==RGB(240,194,82));
 check(healthColor(79)==RGB(240,194,82)&&healthColor(80)==RGB(111,210,160));
 check(healthText()==L"健康度：暂无休息记录");
 cfg.rest=30;restStart=1000;succeeded=false;phase=Phase::Rest;
 markSuccessAt(30999);check(!succeeded&&breakHistory.empty()&&phase==Phase::Rest);
 markSuccessAt(31000);check(succeeded&&breakResults()==L"1");
 markSuccessAt(61000);check(breakResults()==L"1");
 restStart=1000;succeeded=false;phase=Phase::FadeIn;markSuccessAt(31000);
 check(succeeded&&phase==Phase::FadeIn&&breakResults()==L"11");
restKind=RestKind::Test;succeeded=false;scheduledRestAt=1234;phaseBeforeRest=Phase::Preview;
 maskTestConfig=cfg;
 markSuccessAt(30999);check(!succeeded&&breakResults()==L"11");
 markSuccessAt(31000);check(succeeded&&breakResults()==L"11");
 finishRest();check(!isMaskTest()&&scheduledRestAt==1234&&phase==Phase::Preview);
 check(breakResults()==L"11");
 phase=Phase::Rest;succeeded=false;cfg.fadeOut=0;
 beginExit(30999);
 check(breakResults()==L"110"&&healthPercent(completedBreaks(),breakHistory.size())==67);
 check(healthText()==L"健康度 67%：完成 2 次 / 最近 3 次");
 for(int i=0;i<20;++i)recordBreak(i%5!=0);
 check(breakHistory.size()==20&&completedBreaks()==16&&healthPercent(16,20)==80);
 cfg=Config{};
 cfg.fadeOut=0;
 constexpr ULONGLONG cycleStart=1000, dueAt=cycleStart+30*60000;
 phase=Phase::Work;
 resetWork(cycleStart);
 check(workWakeDelay(cycleStart,0)==600000);
 check(workWakeDelay(dueAt-60010,0)==10);
 check(workWakeDelay(dueAt,0)==1000);
 phase=Phase::Preview;
 previewRestAt=dueAt;
 cfg.fullscreen=false;
 check(workWakeDelay(dueAt-5000,0)==5000);
 cfg.fullscreen=true;
 check(workWakeDelay(dueAt-5000,0)==1000);
 phase=Phase::Work;
 resetWork(cycleStart);
 scheduleRest(cycleStart+600000,600000);
 check(idleLatched&&workWakeDelay(cycleStart+600000,600000)==250);
 scheduleRest(cycleStart+605000,0);
 check(!idleLatched&&nextRestAt()==dueAt+605000);
 resetWork(cycleStart);restStart=cycleStart+15*60000;
 restAtBeforeManual=dueAt;phaseBeforeRest=Phase::Work;
 phase=Phase::Rest;restKind=RestKind::Manual;succeeded=false;
 std::wstring beforeManual=breakResults();
 beginExit(restStart+30000);
 check(breakResults()==beforeManual&&scheduledRestAt==dueAt&&nextRestAt()==dueAt);
 check(reminderAction(dueAt-60001)==ReminderAction::Wait);
 check(reminderAction(dueAt-60000)==ReminderAction::Notify);
 check(reminderAction(dueAt)==ReminderAction::Rest);
 phase=Phase::Preview;previewRestAt=dueAt+20000;
 check(reminderAction(dueAt-1)==ReminderAction::Wait);
 check(reminderAction(dueAt)==ReminderAction::Rest);
 phase=Phase::Rest;restKind=RestKind::Manual;succeeded=false;
 beginExit(restStart+60000);
 check(succeeded&&phase==Phase::Work&&!preserveRestDeadline&&breakHistory.back().completed);
 resetWork(cycleStart);
 showPreview(dueAt-20000);
 check(nextRestAt()==dueAt);
 cancelPreview();
 refreshDisplays();
 check(phase==Phase::Work&&nextRestAt()==dueAt);
 showPreview(dueAt+1000);
 check(nextRestAt()==dueAt+61000);
 cancelPreview();
 showPreview(dueAt+2000);
 check(nextRestAt()==dueAt+61000);
 cancelPreview();
 resetWork(cycleStart);
 check(handleFullscreenReminder(dueAt-60000,true)&&fullscreenWaiting&&!fullscreenDeferredAt&&phase==Phase::Work);
 check(workWakeDelay(dueAt-2,0)==2);
 check(!handleFullscreenReminder(dueAt-30000,false)&&!fullscreenWaiting&&
  reminderAction(dueAt-30000)==ReminderAction::Notify);
 check(handleFullscreenReminder(dueAt-1,true)&&fullscreenWaiting&&!fullscreenDeferredAt);
 check(handleFullscreenReminder(dueAt,true)&&!fullscreenWaiting&&fullscreenDeferredAt==dueAt);
 check(handleFullscreenReminder(dueAt+10000,true)&&fullscreenDeferredAt==dueAt);
 check(handleFullscreenReminder(dueAt+11000,false)&&!fullscreenDeferredAt&&phase!=Phase::Preview&&!previewRestAt);
 cancelPreview();
 check(missedNoticeText(Language::SimplifiedChinese,3600)==L"连续用眼时长可能已达60分钟");
 resetWork(cycleStart);
 eyeUseStart=eyeUseMs=0;
 beginEyeUse(cycleStart);
 toggleUserPause(cycleStart+10000);
 check(pauseStarted==cycleStart+10000&&nextRestAt()==dueAt&&eyeUseMs==10000&&!eyeUseStart);
 toggleUserPause(cycleStart+20000);
 check(!pauseStarted&&nextRestAt()==dueAt+10000&&eyeUseStart==cycleStart+20000);
 const auto deferAt=nextRestAt();
 cfg.maxDelay=1;
 check(handleFullscreenReminder(deferAt,true)&&fullscreenDeferredAt==deferAt);
 toggleUserPause(deferAt+20000);
 toggleUserPause(deferAt+40000);
 check(fullscreenDeferredAt==deferAt+20000&&fullscreenLimitAt()==deferAt+80000);
 check(workWakeDelay(fullscreenLimitAt()-5,0)==5);
 auto log=breakResults();
 const auto timeout=fullscreenLimitAt();
 check(handleFullscreenReminder(timeout-1,true)&&breakResults()==log);
 check(handleFullscreenReminder(timeout,true)&&breakResults()==log.substr(1)+L"0");
 check(!fullscreenDeferredAt&&scheduledRestAt==timeout+workIntervalMs()&&missedBreaks==1&&
  noticeEyeUseSeconds==31*60);
 const auto secondDefer=scheduledRestAt;
 cfg.rest=30;
 check(handleFullscreenReminder(secondDefer,true));
 check(handleFullscreenReminder(fullscreenLimitAt(),true)&&missedBreaks==2&&noticeEyeUseSeconds==62*60);
 recordBreak(true);
 check(missedBreaks==0&&eyeUseMs==0);
 cfg=Config{};
 phase=Phase::Work;
 resetWork(cycleStart);
 eyeUseStart=cycleStart;
 eyeUseMs=20*60000;
 const ULONGLONG idleAt=cycleStart+idleLimitMs();
 MONITORINFO monitor{sizeof(monitor)};
 check(GetMonitorInfoW(MonitorFromWindow(nullptr,MONITOR_DEFAULTTOPRIMARY),&monitor)!=0);
 const RECT& screen=monitor.rcMonitor;
 HWND full=CreateWindowW(L"STATIC",nullptr,WS_POPUP,screen.left,screen.top,
  screen.right-screen.left,screen.bottom-screen.top,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 check(full&&fullscreenWindow(full,true));
 ULONGLONG idle=idleLimitMs();
 cfg.fullscreen=false;
 cfg.fullscreenIdleExempt=false;
 check(workIdleLimit(idleAt,idle,full)==idleLimitMs()&&!fullscreenIdleActive);
 cfg.fullscreenIdleExempt=true;
 auto limit=workIdleLimit(idleAt,idle,full);
 check(limit==ULLONG_MAX&&fullscreenIdleActive);
 scheduleRest(idleAt,idle,limit);
 check(!idleLatched&&eyeUseStart==cycleStart&&eyeUseMs==20*60000&&nextRestAt()==dueAt);
 DestroyWindow(full);
 idle+=1000;
 limit=workIdleLimit(idleAt+1000,idle,nullptr);
 check(!fullscreenIdleActive&&limit==idleLimitMs()&&!idle&&lastActivityAt==idleAt+1000&&nextRestAt()==dueAt);
 cfg.fullscreen=true;
 scheduleRest(idleAt,idleLimitMs());
 check(idleLatched&&!eyeUseStart&&!eyeUseMs);
 scheduleRest(idleAt+5000,2000);
 check(!idleLatched&&eyeUseStart==idleAt+3000&&nextRestAt()==idleAt+3000+workIntervalMs());

 // Short screen-off interval preserves prior use. The sleep-inclusive clock
 // then forces a reset even though the accounting clock barely moved.
 resetWork(cycleStart);
 eyeUseStart=0;
 eyeUseMs=20*60000;
 sessionAwayClock=cycleStart+20000;
 sessionAwayTick=90000;
 resumeSession(cycleStart+30000,sessionAwayTick+10000);
 check(!sessionAwayTick&&eyeUseMs==20*60000&&nextRestAt()==dueAt+10000);
 sessionAwayClock=cycleStart+40000;
 sessionAwayTick=120000;
 resumeSession(cycleStart+42000,sessionAwayTick+idleLimitMs()+1);
 check(!sessionAwayTick&&!eyeUseMs&&eyeUseStart==cycleStart+42000&&
  nextRestAt()==dueAt+42000);
 return failures;
}

bool hasHelp(HWND tip,HWND parent,int id,const wchar_t* expected=nullptr) {
 TOOLINFOW tool{sizeof(tool)};
 tool.hwnd=parent;
 tool.uId=reinterpret_cast<UINT_PTR>(GetDlgItem(parent,id));
 if(!tip||!SendMessageW(tip,TTM_GETTOOLINFOW,0,reinterpret_cast<LPARAM>(&tool))||
  !(tool.uFlags&TTF_SUBCLASS))return false;
 wchar_t message[256]{};
 tool.lpszText=message;
 SendMessageW(tip,TTM_GETTEXTW,std::size(message),reinterpret_cast<LPARAM>(&tool));
 return *message&&(!expected||wcscmp(message,expected)==0);
}

int smokeTest(HINSTANCE h,bool first) {
 testMode=true;int result=0;
 if(!writeStartupTarget(L""))return 10;
 if(first&&(cfg.work!=30||cfg.rest!=60||cfg.idle!=10||!cfg.fullscreenIdleExempt||cfg.preview!=60||cfg.opacity!=80||cfg.fadeIn!=10000||
  cfg.fadeOut!=2000||cfg.maxDelay!=10||!cfg.missedNotice||cfg.loginNotice||!cfg.autoCheckUpdates||
  cfg.toastIn!=2000||cfg.toastOut!=1000||cfg.toastHold!=5))return 11;
 std::wstring initialHistory=breakResults();
 cfg.fadeIn=500;
 cfg.fadeOut=500;
 startRest(RestKind::Test);
 if(masks.empty()||!isMaskTest())return 15;
 for(const Overlay& mask:masks)
  if(!GetPropW(mask.background,nonFullscreenProperty))return 66;
 HWND background=masks.front().background, content=masks.front().text;
 auto mousePassThrough=[&] {
  constexpr LONG_PTR required=WS_EX_LAYERED|WS_EX_TRANSPARENT;
  for(HWND w:{background,content})
   if((GetWindowLongPtrW(w,GWL_EXSTYLE)&required)!=required)return false;
  return SendMessageW(background,WM_NCHITTEST,0,0)==HTTRANSPARENT;
 };
 if(!mousePassThrough())return 51;
 if(!IsWindow(content)||GetWindow(content,GW_OWNER)!=background||
  !masks.front().textBitmap||maskVisibility!=0)return 31;
 HBITMAP cachedText=masks.front().textBitmap;
 BYTE layerOpacity=0;
 DWORD layerFlags=0;
 if(!GetLayeredWindowAttributes(background,nullptr,&layerOpacity,&layerFlags)||
  layerOpacity!=1||layerFlags!=LWA_ALPHA)return 30;
 const wchar_t* initialPrompt=breakPrompt();
 animate(restStart+200);
 if(armed||phase!=Phase::FadeIn||breakPrompt()!=initialPrompt||
  maskVisibility<=0||maskVisibility>=1||masks.front().textBitmap!=cachedText)return 16;
 animate(restStart+500);
 BYTE opacity=0;
 if(!GetLayeredWindowAttributes(masks.front().background,nullptr,&opacity,nullptr)||
  opacity!=alpha(cfg.opacity/100.0)||!armed||phase!=Phase::Rest||maskVisibility!=1||!mousePassThrough())return 17;
 HFONT cachedClock=masks.front().clockFont;
 unsigned previousPartials=partialTextUpdates;
 updateRestClock(restStart+1000);
 if(!cachedClock||masks.front().clockFont!=cachedClock||partialTextUpdates<=previousPartials)return 88;
 Overlay& tickingOverlay=masks.front();
 size_t pixelCount=size_t(tickingOverlay.size.cx)*tickingOverlay.size.cy;
 std::vector<DWORD> clockUpdate(tickingOverlay.pixels,tickingOverlay.pixels+pixelCount);
 if(!drawMaskText(tickingOverlay)||
  !std::equal(clockUpdate.begin(),clockUpdate.end(),tickingOverlay.pixels))return 73;
 ULONGLONG testElapsed=ULONGLONG(cfg.rest)+10;
 restStart=now()-testElapsed*1000;
 heartbeat();
 if(phase!=Phase::Rest||!armed||!succeeded||restClockSecond<testElapsed||
  masks.empty()||breakResults()!=initialHistory)return 71;
 const Overlay& testOverlay=masks.front();
 const DWORD* pixelEnd=testOverlay.pixels+size_t(testOverlay.size.cx)*testOverlay.size.cy;
 if(std::find(static_cast<const DWORD*>(testOverlay.pixels),pixelEnd,0xff6fe1a2u)==pixelEnd)return 72;
 ULONGLONG ongoingRestStart=restStart;
 SendMessageW(host,WM_DISPLAYCHANGE,0,0);
 if(phase!=Phase::Rest||!armed||!succeeded||restStart!=ongoingRestStart||masks.empty())return 83;
 background=masks.front().background;
 content=masks.front().text;
 // Simulate cursor displacement with raw input registered and no WM_INPUT or click.
 POINT cursor{};
 if(!inputRegistered||!GetCursorPos(&cursor))return 18;
 origin={cursor.x-10000,cursor.y};
 heartbeat();
 if(phase!=Phase::FadeOut||breakResults()!=initialHistory||!mousePassThrough())return 18;
 animationStart=now()-500;
 animate();
 if(isMaskTest()||phase!=Phase::Work||!masks.empty()||scheduledRestAt||breakResults()!=initialHistory||IsWindow(background)||IsWindow(content))return 19;
 cfg.fadeIn=10000;
 startRest(RestKind::Test);
 if(masks.empty()||breakPrompt()==initialPrompt)return 33;
 updateRestClock(restStart+9999);
 animate(restStart+9999);
 if(armed||phase!=Phase::FadeIn||restClockSecond!=9)return 56;
 beginExit(restStart+9999);
 updateRestClock(restStart+10000);
 if(armed||phase!=Phase::FadeIn)return 57;
 animate(restStart+10000);
 if(!armed||phase!=Phase::Rest||restClockSecond!=10||maskVisibility!=1)return 58;
 beginExit(restStart+10000);
 if(exitVisibility!=1||phase!=Phase::FadeOut)return 34;
 finishRest();
 cfg.fadeIn=0;
 startRest(RestKind::Test);
 if(masks.empty()||phase!=Phase::Rest||maskVisibility!=1||!armed)return 35;
 finishRest();
 readConfig();
 std::wstring originalHistory=breakResults();
 if(originalHistory.size()>breakHistoryLimit-2)originalHistory.erase(0,originalHistory.size()-(breakHistoryLimit-2));
 bool savedNotice=cfg.missedNotice;
 cfg.missedNotice=true;
 cfg.fadeOut=100;
 restStart=1000;phase=Phase::Rest;succeeded=false;
 const auto missesBefore=missedBreaks;
 beginExit(1000);
 if(toast||phase!=Phase::FadeOut||missedBreaks!=missesBefore+1)return 116;
 animate(1100);
 if(!toast||noticeKind!=NoticeKind::Missed||phase!=Phase::Work)return 117;
 destroyToast();
 cfg.fadeOut=0;
 restStart=1000;restWallStart=wallTime();phase=Phase::Rest;succeeded=false;
 const ULONGLONG goalReached=1000+ULONGLONG(cfg.rest)*1000;
 markSuccessAt(goalReached);
 if(breakHistory.back().timestamp!=restWallStart||breakHistory.back().duration!=ULONGLONG(cfg.rest))return 133;
 beginExit(goalReached+17000);
 readHistory();
 if(breakResults()!=originalHistory+L"01"||missedBreaks||toast)return 29;
 const int completedRow=int(breakHistory.size())-1;
 const BreakRecord& completed=breakHistory.back();
 const BreakRecord& missed=breakHistory[completedRow-1];
 if(completed.timestamp!=restWallStart||completed.duration!=ULONGLONG(cfg.rest+17)||
  !missed.timestamp||missed.duration)return 134;
 showBreakHistory();
 HWND historyList=GetDlgItem(historyWindow,historyListId);
 if(!historyWindow||!historyList||ListView_GetItemCount(historyList)!=completedRow+1)return 135;
 HWND historyHeader=ListView_GetHeader(historyList);
 RECT headerBounds{};
 if(!historyHeader||!(GetWindowLongPtrW(historyHeader,GWL_STYLE)&WS_VISIBLE)||
  Header_GetItemCount(historyHeader)!=int(std::size(historyColumns))||
  !GetClientRect(historyHeader,&headerBounds)||IsRectEmpty(&headerBounds))return 141;
 for(int i=0;i<int(std::size(historyColumns));++i) {
  wchar_t label[64]{};
  HDITEMW item{};
  item.mask=HDI_TEXT;
  item.pszText=label;
  item.cchTextMax=int(std::size(label));
  if(!SendMessageW(historyHeader,HDM_GETITEMW,WPARAM(i),reinterpret_cast<LPARAM>(&item))||
   wcscmp(label,tr(historyColumns[i])))return 142;
 }
 auto cell=[&](int row,int column) {
  wchar_t text[100]{};
  LVITEMW item{};
  item.iSubItem=column;
  item.pszText=text;
  item.cchTextMax=int(std::size(text));
  SendMessageW(historyList,LVM_GETITEMTEXTW,WPARAM(row),reinterpret_cast<LPARAM>(&item));
  return std::wstring(text);
 };
 if(cell(0,0)!=tr(Text::HistoryCompleted)||cell(0,1)!=historyTimeText(completed.timestamp)||
  cell(0,2)!=durationText(completed.duration,cfg.language)||
  cell(1,0)!=tr(Text::HistoryMissed)||cell(1,1)!=historyTimeText(missed.timestamp)||
  !cell(1,2).empty())return 136;
 DestroyWindow(historyWindow);
 cfg.missedNotice=savedNotice;

 Config savedConfig=cfg;
 cfg=Config{};
 cfg.fadeIn=0;
 constexpr ULONGLONG cycleStart=1000, dueAt=cycleStart+30*60000;
 resetWork(cycleStart);
 SendMessageW(host,WM_DISPLAYCHANGE,0,0);
 if(scheduledRestAt!=dueAt||phase!=Phase::Work)return 84;
 SendMessageW(host,TRAY,1,WM_LBUTTONUP);
 if(!masks.empty()||phase!=Phase::Work||scheduledRestAt!=dueAt)return 80;
 runTrayCommand(restNow);
 if(masks.empty()||restKind!=RestKind::Manual)return 40;
 HMENU restMenu=createTrayMenu();
 if(!restMenu)return 159;
 bool commandsAvailable=true;
 for(UINT command:{pauseReminders,openOptions,viewHistory,quit})
  commandsAvailable&=GetMenuState(restMenu,command,MF_BYCOMMAND)==MF_ENABLED;
 bool alreadyResting=(GetMenuState(restMenu,restNow,MF_BYCOMMAND)&MF_GRAYED)!=0;
 DestroyMenu(restMenu);
 if(!commandsAvailable||!alreadyResting)return 159;
 runTrayCommand(openOptions);
 if(!settings||!IsWindowVisible(settings)||phase!=Phase::Rest||masks.empty())return 160;
 DestroyWindow(settings);
 runTrayCommand(viewHistory);
 if(!historyWindow||phase!=Phase::Rest||masks.empty())return 160;
 DestroyWindow(historyWindow);
 beginExit(restStart+30000);
 if(phase!=Phase::FadeOut||breakResults()!=originalHistory+L"01")return 45;
 animationStart=now()-cfg.fadeOut;
 animate();
 if(!masks.empty()||breakResults()!=originalHistory+L"01"||phase!=Phase::Work||
  scheduledRestAt!=dueAt||nextRestAt()!=dueAt)return 41;
 if(reminderAction(dueAt-60000)!=ReminderAction::Notify||
  reminderAction(dueAt)!=ReminderAction::Rest)return 42;
 cfg.fullscreen=false;
 cfg.idle=240;
 scheduleRest(dueAt,0);
 if(masks.empty()||phase!=Phase::Rest||restKind!=RestKind::Scheduled)return 44;
 finishRest();

 cfg.fadeOut=0;
 resetWork(cycleStart);
 phase=Phase::Preview;
 previewRestAt=dueAt;
 runTrayCommand(restNow);
 beginExit(restStart+30000);
 if(phase!=Phase::Preview||nextRestAt()!=dueAt||breakResults()!=originalHistory+L"01")return 43;
 cancelPreview();
 cfg.fadeIn=0;
 cfg.preview=60;
 showPreview(dueAt-5000);
 if(!toast||!handleFullscreenReminder(dueAt-4000,true)||toast||phase!=Phase::Preview||
  !fullscreenWaiting||nextRestAt()!=dueAt)return 177;
 if(handleFullscreenReminder(dueAt-3000,false)||fullscreenWaiting||
  reminderAction(dueAt-3000)!=ReminderAction::Wait||reminderAction(dueAt)!=ReminderAction::Rest)return 178;
 cancelPreview();
 if(!handleFullscreenReminder(dueAt-1000,true)||toast||fullscreenDeferredAt||!fullscreenWaiting)return 95;
 if(!handleFullscreenReminder(dueAt,true)||!toast||!isDeferredNotice()||fullscreenDeferredAt!=dueAt)return 111;
 if(!handleFullscreenReminder(dueAt+1,false)||masks.empty()||phase!=Phase::Rest||toast||previewRestAt)return 96;
 finishRest();
 startRest(RestKind::Test);
 if(masks.empty()||!armed)return 97;
 inputRegistered=false;
 SendMessageW(masks.front().background,WM_KEYDOWN,VK_ESCAPE,1L<<30);
 if(phase!=Phase::Rest)return 98;
 SendMessageW(masks.front().background,WM_KEYDOWN,VK_ESCAPE,0);
 if(!masks.empty()||phase!=Phase::Work)return 99;
 auto savedHistory=breakHistory;
 unsigned savedMissed=missedBreaks;
 ULONGLONG savedEyeUse=eyeUseMs,savedEyeStart=eyeUseStart;
 eyeUseMs=0;
 eyeUseStart=cycleStart;
 cfg.fullscreen=true;
 cfg.maxDelay=1;
 resetWork(cycleStart);
 if(!handleFullscreenReminder(dueAt,true))return 108;
 const auto limit=fullscreenLimitAt();
 if(!handleFullscreenReminder(limit,true)||!toast||!isMissedNotice()||isNoticeTest()||
  !masks.empty()||nextRestAt()!=limit+workIntervalMs()||breakHistory.back().completed)return 109;
 const auto expectedMissed=missedBreaks;
 if(eyeUseMs!=31*60000||noticeEyeUseSeconds!=31*60)return 112;
 missedBreaks=0;
 eyeUseMs=0;
 readHistory();
 if(missedBreaks!=expectedMissed||eyeUseMs!=31*60000||breakHistory.back().completed)return 110;
 destroyToast();
 cfg.missedNotice=false;
 startRest(RestKind::Scheduled);
 beginExit(restStart+1000);
 if(missedBreaks!=expectedMissed+1||breakHistory.back().completed||toast)return 118;

 breakHistory=savedHistory;
 missedBreaks=savedMissed;
 eyeUseMs=savedEyeUse;
 eyeUseStart=savedEyeStart;
 historyDirty=true;
 saveHistory();
 destroyToast();
 cfg=savedConfig;
 resetWork();
 scheduledRestAt=0;
 initialHistory=breakResults();
 HWND mask=CreateWindowExW(WS_EX_LAYERED,L"EyeRest.Mask",L"Test",WS_POPUP,0,0,640,480,nullptr,nullptr,h,nullptr);
 wchar_t systemDirectory[MAX_PATH]{};
 if(!GetSystemDirectoryW(systemDirectory,MAX_PATH))return 74;
 const std::wstring otherStartup=std::wstring(systemDirectory)+L"\\notepad.exe";
 if(!writeStartupTarget(otherStartup))return 74;
 settings=createSettingsWindow();
 if(!mask||!settings||!settingsList)result=3;
 HWND originalSettings=settings;
 if(!offerStartupSwitch||!settings||settingsChecked(startupId))return 90;
 RECT defaultClient{};
 GetClientRect(settings,&defaultClient);
 if(defaultClient.right!=scale(settings,400)||defaultClient.bottom!=scale(settings,500))return 158;
 RECT defaultLabel{},defaultEdit{};
 GetWindowRect(GetDlgItem(settingsList,301),&defaultLabel);
 GetWindowRect(GetDlgItem(settingsList,101),&defaultEdit);
 if(defaultEdit.left<defaultLabel.right||defaultEdit.bottom<=defaultLabel.top)return 124;
 LOGFONTW face{},headingFace{};
 if(!GetObjectW(settingsFont,sizeof(face),&face)||!GetObjectW(settingsHeadingFont,sizeof(headingFace),&headingFace)||
  wcscmp(face.lfFaceName,systemUiFont.lfFaceName)||std::abs(headingFace.lfHeight)<=std::abs(face.lfHeight))return 125;
 LONG_PTR style=GetWindowLongPtrW(settings,GWL_STYLE);
 if((style&WS_CAPTION)!=WS_CAPTION||!(style&WS_MINIMIZEBOX)||(style&WS_MAXIMIZEBOX))return 126;
 SendMessageW(settings,WM_SYSCOMMAND,SC_MAXIMIZE,0);
 if(IsZoomed(settings))return 126;
 for(int id:{loginNoticeId,switchStartupId})
  if(GetWindowLongPtrW(GetDlgItem(settingsList,id),GWL_STYLE)&WS_VISIBLE)return 138;
 if(!IsRectEmpty(&startupGuide))return 138;
 SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_CHECKED,0);
 SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(startupId,BN_CLICKED),0);
 for(int id:{loginNoticeId,switchStartupId})
  if(!(GetWindowLongPtrW(GetDlgItem(settingsList,id),GWL_STYLE)&WS_VISIBLE))return 137;
 if(IsRectEmpty(&startupGuide))return 137;
 SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_UNCHECKED,0);
 SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(startupId,BN_CLICKED),0);
 showToast(NoticeKind::Started);
 ShowWindow(settings,SW_SHOWNOACTIVATE);
 if(!toast||noticeKind!=NoticeKind::Started)return 91;
 if(toastFadeOutAt-toastStart!=ULONGLONG(cfg.toastIn)+ULONGLONG(cfg.toastHold)*1000||
  toastOptions().toastOut!=cfg.toastOut)return 143;
 destroyToast();
 const Config beforeTiming=cfg;
 cfg.fullscreen=false;
 cfg.fadeIn=0;
 scheduledRestAt=now()+previewLeadMs();
 scheduleRest(now(),0);
 if(phase!=Phase::Preview||noticeKind!=NoticeKind::Regular||!toast||!IsWindowVisible(settings))return 153;
 scheduleRest(nextRestAt(),0);
 if(phase!=Phase::Rest||restKind!=RestKind::Scheduled||masks.empty()||!IsWindowVisible(settings))return 154;
 finishRest();
 cancelPreview();
 cfg=beforeTiming;
 resetWork();
 scheduledRestAt=0;
 ShowWindow(settings,SW_HIDE);
 if(settingsChanged())return 92;
 HMENU menu=createTrayMenu();
 if(!menu||GetMenuItemCount(menu)!=9||GetMenuItemID(menu,2)!=pauseReminders||
  GetMenuItemID(menu,3)!=restNow||GetMenuItemID(menu,6)!=viewHistory)return 46;
 MENUITEMINFOW healthSeparator{sizeof(healthSeparator)};
 healthSeparator.fMask=MIIM_FTYPE;
 if(!GetMenuItemInfoW(menu,1,TRUE,&healthSeparator)||!(healthSeparator.fType&MFT_SEPARATOR))return 139;
 if(!GetMenuItemInfoW(menu,7,TRUE,&healthSeparator)||!(healthSeparator.fType&MFT_SEPARATOR)||
  GetMenuItemID(menu,8)!=quit)return 115;
 wchar_t trayHealth[128]{};
 wchar_t pauseLabel[96]{};
 GetMenuStringW(menu,pauseReminders,pauseLabel,96,MF_BYCOMMAND);
 if(wcscmp(pauseLabel,tr(Text::PauseReminders)))return 101;
 HICON runningIcon=appIcon();
 runTrayCommand(pauseReminders);
 HICON pausedIcon=appIcon();
 if(!pausedIcon||pausedIcon==runningIcon||SendMessageW(settings,WM_GETICON,ICON_BIG,0)!=reinterpret_cast<LRESULT>(pausedIcon)||
  SendMessageW(settings,WM_GETICON,ICON_SMALL,0)!=reinterpret_cast<LRESULT>(pausedIcon))return 113;
 HMENU pausedMenu=createTrayMenu();
 GetMenuStringW(pausedMenu,pauseReminders,pauseLabel,96,MF_BYCOMMAND);
 if(!pauseStarted||wcscmp(pauseLabel,tr(Text::ResumeReminders))||
  !(GetMenuState(pausedMenu,restNow,MF_BYCOMMAND)&MF_GRAYED))return 102;
 DestroyMenu(pausedMenu);
 runTrayCommand(pauseReminders);
 if(pauseStarted||SendMessageW(settings,WM_GETICON,ICON_BIG,0)!=reinterpret_cast<LRESULT>(runningIcon))return 103;
 GetMenuStringW(menu,6,trayHealth,128,MF_BYPOSITION);
 if(healthText()+L"..."!=trayHealth){DestroyMenu(menu);return 67;}
 for(int item=0;item<GetMenuItemCount(menu);++item) {
  wchar_t label[128]{};
  GetMenuStringW(menu,item,label,128,MF_BYPOSITION);
  if(wcsstr(label,L"测试")){DestroyMenu(menu);return 47;}
 }
 DestroyMenu(menu);
 showTestWindow(settings);
 if(!testWindow||GetWindow(testWindow,GW_OWNER)!=settings)return 144;
 HWND maskTestButton=GetDlgItem(testWindow,maskTestId), toastTestButton=GetDlgItem(testWindow,toastTestId);
 wchar_t maskLabel[16]{}, toastLabel[16]{};
 GetWindowTextW(maskTestButton,maskLabel,16);
 GetWindowTextW(toastTestButton,toastLabel,16);
 if(wcscmp(maskLabel,tr(Text::TestOverlay))||wcscmp(toastLabel,tr(Text::TestNotice)))return 48;
 auto testHelpMatchesLanguage=[] {
  if(!testTip||GetWindow(testTip,GW_OWNER)!=testWindow||
   SendMessageW(testTip,TTM_GETTOOLCOUNT,0,0)!=testCount)return false;
  for(const auto& button:testButtons)
   if(!hasHelp(testTip,testWindow,button.id,tr(button.help)))return false;
  return true;
 };
 if(!testHelpMatchesLanguage())return 85;
 SetDlgItemTextW(settingsList,102,L"17");
 SetDlgItemTextW(settingsList,106,L"63");
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(maskTestId,BN_CLICKED),reinterpret_cast<LPARAM>(maskTestButton));
 if(masks.empty()||!isMaskTest()||settings!=originalSettings||
  maskOptions().rest!=17||maskOptions().opacity!=63||cfg.rest!=savedConfig.rest||
  cfg.opacity!=savedConfig.opacity)return 49;
 finishRest();
 if(scheduledRestAt||breakResults()!=initialHistory)return 50;
 SetDlgItemTextW(settingsList,102,std::to_wstring(cfg.rest).c_str());
 SetDlgItemTextW(settingsList,106,std::to_wstring(cfg.opacity).c_str());
 SetDlgItemTextW(settingsList,111,L"13");
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(toastTestId,BN_CLICKED),reinterpret_cast<LPARAM>(toastTestButton));
 if(!toast||!isNoticeTest()||phase!=Phase::Work||scheduledRestAt||settings!=originalSettings)return 20;
 if(toastOptions().toastHold!=13||cfg.toastHold!=savedConfig.toastHold)return 87;
 SetDlgItemTextW(settingsList,111,std::to_wstring(cfg.toastHold).c_str());
 size_t toastPixels=size_t(toastOverlay.size.cx)*toastOverlay.size.cy;
 std::vector<DWORD> initialToast(toastOverlay.pixels,toastOverlay.pixels+toastPixels);
 ULONGLONG actualToastStart=toastStart;
 toastStart-=1000;
 scheduledRestAt=now()+workIntervalMs();
 heartbeat();
 toastStart=actualToastStart;
 if(!toast||!std::equal(initialToast.begin(),initialToast.end(),toastOverlay.pixels)||
  workWakeDelay(now(),0)<=1000)return 77;
 scheduledRestAt=0;
 if(GetWindowLongPtrW(toast,GWL_EXSTYLE)&WS_EX_TRANSPARENT)return 52;
 HWND toastText=toastOverlay.text;
 if(!IsWindow(toastText)||GetWindow(toastText,GW_OWNER)!=toast||
  !toastOverlay.textBitmap||toastVisibility!=(cfg.toastIn==0?1.0:0.0))return 36;
 ULONGLONG hold=ULONGLONG(toastOptions().toastHold)*1000;
 if(toastFadeOutAt-toastStart!=ULONGLONG(cfg.toastIn)+hold)return 21;
 toastStart=now()-cfg.toastIn;
 toastFadeOutAt=toastStart+cfg.toastIn+hold;
 animate();
 if(!GetLayeredWindowAttributes(toast,nullptr,&opacity,nullptr)||opacity!=alpha(cfg.opacity/100.0)||toastVisibility!=1)return 22;
 toastFadeOutAt=now()-cfg.toastOut;
 animate();
 if(toast||isNoticeTest()||phase!=Phase::Work||scheduledRestAt||breakResults()!=initialHistory||IsWindow(toastText))return 23;

 auto delayVisible=[] {
  return (GetWindowLongPtrW(GetDlgItem(settingsList,maxDelayId),GWL_STYLE)&WS_VISIBLE)!=0;
 };
 RECT fullscreenField{},delayLabel{};
 GetWindowRect(GetDlgItem(settingsList,fullscreenId),&fullscreenField);
 GetWindowRect(GetDlgItem(settingsList,301+maxDelayIndex),&delayLabel);
 if(!delayVisible()||IsRectEmpty(&delayGuide)||delayLabel.top<fullscreenField.bottom||
  delayLabel.left<=fullscreenField.left)return 104;
 SendDlgItemMessageW(settingsList,fullscreenId,BM_SETCHECK,BST_UNCHECKED,0);
 SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(fullscreenId,BN_CLICKED),0);
 if(delayVisible()||!IsRectEmpty(&delayGuide))return 105;
 if(!(GetWindowLongPtrW(GetDlgItem(testWindow,missedTestId),GWL_STYLE)&WS_VISIBLE))return 105;
 SendDlgItemMessageW(settingsList,fullscreenId,BM_SETCHECK,BST_CHECKED,0);
 SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(fullscreenId,BN_CLICKED),0);
 if(!delayVisible())return 106;
 SetDlgItemTextW(settingsList,maxDelayId,L"24");
 HWND fullscreenTest=GetDlgItem(testWindow,fullscreenTestId);
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(fullscreenTestId,BN_CLICKED),
  reinterpret_cast<LPARAM>(fullscreenTest));
 if(!toast||!isNoticeTest()||!isDeferredNotice()||phase!=Phase::Work||scheduledRestAt||
  toastOptions().maxDelay!=24||cfg.maxDelay==24||toastTitle(toastOptions()).find(L"24")==std::wstring::npos)return 93;
 SetDlgItemTextW(settingsList,maxDelayId,std::to_wstring(cfg.maxDelay).c_str());
 HWND movedNotice=toast;
 ULONGLONG movedNoticeEnd=toastFadeOutAt;
 refreshDisplays();
 if(toast!=movedNotice||toastFadeOutAt!=movedNoticeEnd||!isDeferredNotice())return 94;
 RECT previousNotice{};
 GetWindowRect(toast,&previousNotice);
 const int noticeOpacity=toastOptions().opacity;
 SetDlgItemTextW(settingsList,101,L"42");
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(missedTestId,BN_CLICKED),0);
 RECT missedPreview{};
 GetWindowRect(toast,&missedPreview);
 if(!toast||!isMissedNotice()||!isNoticeTest()||!EqualRect(&previousNotice,&missedPreview)||
  toastOptions().opacity!=noticeOpacity||toastEyeUseSeconds!=42*60||
  cfg.work!=savedConfig.work||scheduledRestAt||breakResults()!=initialHistory)return 107;
 SetDlgItemTextW(settingsList,101,std::to_wstring(cfg.work).c_str());
 destroyToast();
 showPreview();
 ULONGLONG scheduledPreview=previewRestAt;
 ULONGLONG naturalFadeOut=toastFadeOutAt;
 if(cfg.toastIn>0) {
  toastStart=now()-cfg.toastIn/2;
  animate();
 }
 double shownToast=toastVisibility;
 SendMessageW(toast,WM_LBUTTONUP,0,0);
 if(phase!=Phase::Preview||previewRestAt!=scheduledPreview||scheduledRestAt)return 24;
 if(cfg.toastOut==0) {
  if(toast)return 25;
 } else {
  if(!toast||toastFadeOutAt>=naturalFadeOut||toastExitVisibility!=shownToast)return 26;
  ULONGLONG clickedAt=toastFadeOutAt;
  SendMessageW(toast,WM_LBUTTONUP,0,0);
  if(toastFadeOutAt!=clickedAt)return 27;
  toastFadeOutAt=now()-cfg.toastOut;
  animate();
  if(toast||phase!=Phase::Preview||previewRestAt!=scheduledPreview)return 28;
 }
 cancelPreview();
 if(!result) {
  if(settingsChecked(startupId))return 75;
  ULONGLONG beforeAppearanceSave=now()+60*60000;
  scheduledRestAt=beforeAppearanceSave;
  SetDlgItemTextW(settingsList,106,L"77");
  SendMessageW(settings,WM_COMMAND,IDOK,0);
  if(cfg.opacity!=77||scheduledRestAt!=beforeAppearanceSave||settingsChecked(startupId)||
   CompareStringOrdinal(readStartupTarget().c_str(),-1,otherStartup.c_str(),-1,TRUE)!=CSTR_EQUAL)return 76;
  Language selectedLanguage=cfg.language==Language::English?Language::SimplifiedChinese:Language::English;
  if(SendDlgItemMessageW(settingsList,languageId,CB_GETCOUNT,0,0)!=2)return 78;
  SetDlgItemTextW(settingsList,106,L"78");
  SendDlgItemMessageW(settingsList,languageId,CB_SETCURSEL,WPARAM(selectedLanguage),0);
  SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(languageId,CBN_SELCHANGE),
   reinterpret_cast<LPARAM>(GetDlgItem(settingsList,languageId)));
  wchar_t storedLocale[16]{};
  GetPrivateProfileStringW(L"EyeRest",L"Language",L"",storedLocale,16,ini.c_str());
  int opacityDraft=0;
  if(wcscmp(storedLocale,languageKey(selectedLanguage))||
   GetPrivateProfileIntW(L"EyeRest",L"OpacityPercent",0,ini.c_str())!=77||
   cfg.opacity!=77||!readField(fields[5],opacityDraft)||opacityDraft!=78||!settingsChanged())return 79;
  SetDlgItemTextW(settingsList,106,L"77");
  wchar_t settingsTitle[64]{}, languageLabel[32]{};
  GetWindowTextW(settings,settingsTitle,64);
  GetDlgItemTextW(settingsList,languageLabelId,languageLabel,32);
  if(cfg.language!=selectedLanguage||appCaption(Text::Settings)!=settingsTitle||
   wcscmp(languageLabel,tr(Text::Language))||scheduledRestAt!=beforeAppearanceSave)return 79;
  if(!testHelpMatchesLanguage())return 85;
  HWND advancedButton=GetDlgItem(settings,advancedId);
  auto toggleAdvanced=[&](bool checked) {
   if(checked!=settingsAdvanced)SendMessageW(advancedButton,BM_CLICK,0,0);
  };
  auto visibleStyle=[&](int id) {
   return (GetWindowLongPtrW(GetDlgItem(settingsList,id),GWL_STYLE)&WS_VISIBLE)!=0;
  };
  auto rowsInOrder=[&](std::initializer_list<int> ids) {
   LONG previous=-1;
   for(int id:ids) {
    RECT bounds{};
    if(!GetWindowRect(GetDlgItem(settingsList,id),&bounds))return false;
    MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&bounds),2);
    if(!visibleStyle(id)||bounds.top<=previous)return false;
    previous=bounds.top;
   }
   return true;
  };
  SendMessageW(settingsList,WM_VSCROLL,SB_TOP,0);
  LONG_PTR advancedStyle=GetWindowLongPtrW(advancedButton,GWL_STYLE);
  if((advancedStyle&(BS_TYPEMASK|BS_PUSHLIKE))!=(BS_AUTOCHECKBOX|BS_PUSHLIKE))return 69;
  if(settingsAdvanced||visibleStyle(displayHeading)||visibleStyle(otherHeading)||
   !rowsInOrder({restHeading,101,102,fullscreenId,maxDelayId,missedNoticeId,previewHeading,104,runningHeading,
    languageLabelId,startupId,aboutHeading,versionId,autoUpdateId}))
   return 61;
  RECT updateCheck{}, updateButton{}, versionLine{};
  if(!GetWindowRect(GetDlgItem(settingsList,autoUpdateId),&updateCheck)||
   !GetWindowRect(GetDlgItem(settingsList,checkUpdateId),&updateButton)||
   !GetWindowRect(GetDlgItem(settingsList,versionId),&versionLine)||
   versionLine.right>=updateButton.left||versionLine.top<updateButton.top||versionLine.bottom>updateButton.bottom||
   updateCheck.top<updateButton.bottom||updateCheck.right!=updateButton.right)return 174;
  for(int id:{fullscreenId,fullscreenIdleId,missedNoticeId,startupId,loginNoticeId,autoUpdateId}) {
   auto style=GetWindowLongPtrW(GetDlgItem(settingsList,id),GWL_STYLE);
   if((style&(BS_LEFTTEXT|BS_CENTER))!=(BS_LEFTTEXT|BS_LEFT))return 174;
  }
  wchar_t versionLabel[80]{};
  GetDlgItemTextW(settingsList,versionId,versionLabel,80);
  if(currentVersion()==updates::Version{}||currentVersionCaption()!=versionLabel||
   settingsChecked(autoUpdateId)!=cfg.autoCheckUpdates)return 175;
  for(int i=0;i<fieldCount;++i)
   if(visibleStyle(fields[i].id)==fields[i].advanced||visibleStyle(301+i)==fields[i].advanced)return 68;
  toggleAdvanced(true);
  wchar_t advancedTitle[32]{}, holdLabel[32]{}, mouseLabel[64]{}, opacityLabel[32]{};
  GetWindowTextW(advancedButton,advancedTitle,32);
  GetDlgItemTextW(settingsList,310,holdLabel,32);
  GetDlgItemTextW(settingsList,304,mouseLabel,64);
  GetDlgItemTextW(settingsList,306,opacityLabel,32);
  if(!settingsAdvanced||SendMessageW(advancedButton,BM_GETCHECK,0,0)!=BST_CHECKED||
   wcscmp(advancedTitle,tr(Text::AdvancedExpanded))||wcscmp(holdLabel,tr(Text::ToastHold))||
   wcscmp(mouseLabel,tr(Text::MouseDistance))||wcscmp(opacityLabel,tr(Text::Opacity))||
   IsRectEmpty(&fullscreenIdleGuide)||
   !rowsInOrder({restHeading,101,102,103,fullscreenIdleId,fullscreenId,maxDelayId,missedNoticeId,previewHeading,104,
    displayHeading,106,107,108,109,111,110,otherHeading,105,runningHeading,languageLabelId,startupId,
    aboutHeading,versionId,autoUpdateId}))return 62;
  RECT normalList{};
  GetClientRect(settingsList,&normalList);
  for(const Field& f:fields) {
   HWND edit=GetDlgItem(settingsList,f.id);
   RECT bounds{};
   if(!GetWindowRect(edit,&bounds)){result=4;continue;}
   MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&bounds),2);
   if(bounds.left<0||bounds.right>normalList.right||IsRectEmpty(&bounds))result=4;
  }
  for(int id=restHeading;id<=aboutHeading;++id)
   if(SendDlgItemMessageW(settingsList,id,WM_GETFONT,0,0)!=reinterpret_cast<LRESULT>(settingsHeadingFont))
    result=53;
  // Exercise both layouts while scrolled. Every edit must keep its value and its own row.
  HWND firstEdit=GetDlgItem(settingsList,101);
  Config idleDraft=cfg;
  SetWindowTextW(firstEdit,L"10");
  SetDlgItemTextW(settingsList,fields[idleIndex].id,L"10");
  if(readSettingsDraft(settings,SettingsInput::Save,idleDraft))return 162;
  SetDlgItemTextW(settingsList,fields[idleIndex].id,L"9");
  SendDlgItemMessageW(settingsList,fullscreenIdleId,BM_SETCHECK,BST_UNCHECKED,0);
  if(!readSettingsDraft(settings,SettingsInput::Save,idleDraft)||idleDraft.idle!=9||idleDraft.fullscreenIdleExempt)return 163;
  SetDlgItemTextW(settingsList,fields[idleIndex].id,std::to_wstring(cfg.idle).c_str());
  SendDlgItemMessageW(settingsList,fullscreenIdleId,BM_SETCHECK,cfg.fullscreenIdleExempt?BST_CHECKED:BST_UNCHECKED,0);
  for(int i=0;i<fieldCount;++i)
   if(!hasHelp(settingsTip,settingsList,301+i,tr(fields[i].help))||
    !hasHelp(settingsTip,settingsList,fields[i].id,tr(fields[i].help)))return 165;
  for(int id:{fullscreenIdleId,fullscreenId,missedNoticeId,languageLabelId,languageId,startupId,loginNoticeId,switchStartupId})
   if(!hasHelp(settingsTip,settingsList,id))return 165;
  if(!hasHelp(settingsTip,settingsList,fullscreenId,tr(Text::DelayFullscreenHelp))||
   !hasHelp(settingsTip,settingsList,fullscreenIdleId,tr(Text::FullscreenIdleHelp))||
   !hasHelp(settingsTip,settingsList,autoUpdateId,tr(Text::AutoCheckUpdatesHelp))||
   !hasHelp(settingsTip,settingsList,checkUpdateId,tr(Text::CheckUpdatesHelp))||
   !hasHelp(settingsTip,settings,advancedId))return 165;
  SetWindowTextW(firstEdit,L"37");
  for(int pass=0;pass<8;++pass) {
   bool compact=pass%2!=0;
   SetWindowPos(settings,nullptr,0,0,scale(settings,compact?280:480),scale(settings,310),
    SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
   SendMessageW(settingsList,WM_VSCROLL,pass%3?SB_BOTTOM:SB_TOP,0);
   RECT listClient{};
   GetClientRect(settingsList,&listClient);
   for(int i=0;i<fieldCount;++i) {
    RECT label{}, edit{}, overlap{};
    GetWindowRect(GetDlgItem(settingsList,301+i),&label);
    GetWindowRect(GetDlgItem(settingsList,fields[i].id),&edit);
    MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&edit),2);
    MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&label),2);
    if(IsRectEmpty(&edit)||edit.left<0||edit.right>listClient.right||
     (compact?(edit.left!=label.left||edit.top-label.bottom!=scale(settings,3)):(edit.left<label.right))||
     IntersectRect(&overlap,&edit,&label))result=54;
    if(compact&&(i==0||i==maxDelayIndex)) {
     RECT following{};
     GetWindowRect(GetDlgItem(settingsList,i==0?302:missedNoticeId),&following);
     MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&following),2);
     if(following.top-edit.bottom<=edit.top-label.bottom)return 120;
    }
   }
   wchar_t kept[8]{};
   GetWindowTextW(firstEdit,kept,8);
   if(wcscmp(kept,L"37"))result=55;
  }
  // Verify the title bar and footer at the minimum interactive window height.
  MINMAXINFO minimum{};
  SendMessageW(settings,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&minimum));
  SetWindowPos(settings,nullptr,0,0,scale(settings,280),minimum.ptMinTrackSize.y,SWP_NOMOVE|SWP_NOZORDER);
  SendMessageW(settingsList,WM_VSCROLL,SB_TOP,0);
  RECT advancedBefore{}, advancedAfter{}, listBounds{};
  GetWindowRect(advancedButton,&advancedBefore);
  SendMessageW(settingsList,WM_VSCROLL,SB_BOTTOM,0);
  GetWindowRect(advancedButton,&advancedAfter);
  GetWindowRect(settingsList,&listBounds);
  if(!EqualRect(&advancedBefore,&advancedAfter)||IsRectEmpty(&advancedAfter)||
   advancedAfter.bottom>listBounds.top)return 70;
  GetWindowRect(GetDlgItem(settingsList,versionId),&versionLine);
  GetWindowRect(GetDlgItem(settingsList,autoUpdateId),&updateCheck);
  GetWindowRect(GetDlgItem(settingsList,checkUpdateId),&updateButton);
  if(updateButton.top<listBounds.top||versionLine.top<updateButton.top||versionLine.bottom>updateButton.bottom||
   versionLine.right>=updateButton.left||updateCheck.top<updateButton.bottom||
   updateCheck.right!=updateButton.right||updateCheck.bottom>listBounds.bottom)return 174;
  RECT field{}, area{}, client{};
  GetClientRect(settings,&client);
  MapWindowPoints(nullptr,settings,reinterpret_cast<POINT*>(&listBounds),2);
  auto visibleControl=[&](int id) {
   return (GetWindowLongPtrW(GetDlgItem(settings,id),GWL_STYLE)&WS_VISIBLE)!=0;
  };
  for(const auto& button:testButtons)if(visibleControl(button.id))return 7;
  RECT previousAction{};
  for(int id:{openTestsId,defaultsId,IDOK}) {
   RECT action{};
   if(!visibleControl(id)||!GetWindowRect(GetDlgItem(settings,id),&action))return 7;
   if(id!=openTestsId&&(action.left-previousAction.right!=scale(settings,8)||action.top!=previousAction.top||
    action.bottom!=previousAction.bottom||action.right-action.left!=previousAction.right-previousAction.left))return 7;
   previousAction=action;
  }
  const int draftScroll=settingsScroll;
  ShowWindow(settings,SW_SHOWNOACTIVATE);
  SendMessageW(settings,WM_COMMAND,MAKEWPARAM(openTestsId,BN_CLICKED),0);
  if(!testWindow||!visibleControl(IDOK)||!visibleControl(settingsListId))return 144;
  ShowWindow(testWindow,SW_SHOWNOACTIVATE);
  if(!IsWindowVisible(settings)||!IsWindowVisible(testWindow))return 144;
  GetClientRect(testWindow,&client);
  if(client.right!=scale(testWindow,400)||
   client.bottom!=std::min(scale(testWindow,500),testPageHeight(testWindow,testFont,testHeadingFont)))return 158;
  auto testTextFits=[&](int id,Text text,HFONT face) {
   HWND label=GetDlgItem(testWindow,id);
   RECT bounds{};
   wchar_t value[128]{};
   return IsWindowVisible(label)&&GetClientRect(label,&bounds)&&GetWindowTextW(label,value,128)&&
    wcscmp(value,tr(text))==0&&bounds.bottom>=testLabelHeight(testWindow,face,bounds.right,text);
  };
  auto testPageTextFits=[&] {
   RECT heading{}, firstButton{};
   GetWindowRect(GetDlgItem(testWindow,testFlowHeading),&heading);
   GetWindowRect(GetDlgItem(testWindow,flowTestId),&firstButton);
   return testTextFits(testHintId,Text::TestPageHint,testFont)&&
    testTextFits(testFlowHeading,Text::FlowTests,testHeadingFont)&&firstButton.top>=heading.bottom;
  };
  if(!testPageTextFits())return 86;
  std::vector<RECT> buttons;
  for(int id:{maskTestId,toastTestId,fullscreenTestId,missedTestId,flowTestId,fullscreenFlowTestId,idleFlowTestId,backFromTestsId}) {
   RECT bounds{};
   HWND button=GetDlgItem(testWindow,id);
   if(!IsWindowVisible(button)||!GetWindowRect(button,&bounds))return 145;
   MapWindowPoints(nullptr,testWindow,reinterpret_cast<POINT*>(&bounds),2);
   if(IsRectEmpty(&bounds)||bounds.left<0||bounds.right>client.right||
    bounds.top<0||bounds.bottom>client.bottom)return 145;
   for(const RECT& other:buttons) {
    RECT overlap{};
    if(IntersectRect(&overlap,&bounds,&other)||bounds.right-bounds.left!=other.right-other.left||
     bounds.bottom-bounds.top!=other.bottom-other.top)return 145;
   }
   buttons.push_back(bounds);
  }
  MINMAXINFO testMinimum{};
  SendMessageW(testWindow,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&testMinimum));
  SetWindowPos(testWindow,nullptr,0,0,testMinimum.ptMinTrackSize.x,testMinimum.ptMinTrackSize.y,
   SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
  if(!testPageTextFits())return 86;
  SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(backFromTestsId,BN_CLICKED),0);
  if(testWindow||!IsWindowVisible(settings)||!visibleControl(IDOK)||!visibleControl(settingsListId)||
   settingsScroll!=draftScroll)return 146;
  ShowWindow(settings,SW_HIDE);
  GetClientRect(settingsList,&area);

  SendMessageW(settingsList,WM_VSCROLL,SB_TOP,0);
  RECT firstAtTop{},lastAtTop{};
  GetWindowRect(GetDlgItem(settingsList,101),&firstAtTop);
  GetWindowRect(GetDlgItem(settingsList,autoUpdateId),&lastAtTop);
  unsigned layoutBefore=settingsLayoutCount;
  for(int i=0;i<4;++i) {
   SendMessageW(settings,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
   SendMessageW(settingsList,WM_VSCROLL,SB_LINEUP,0);
  }
  if(settingsScroll||layoutBefore!=settingsLayoutCount)return 121;
  SendMessageW(settings,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(-WHEEL_DELTA)),0);
  if(settingsScroll<=0||settingsLayoutCount!=layoutBefore)return 122;
  SendMessageW(settingsList,WM_VSCROLL,SB_BOTTOM,0);
  int bottom=settingsScroll;
  RECT firstAtBottom{},lastAtBottom{};
  GetWindowRect(GetDlgItem(settingsList,101),&firstAtBottom);
  GetWindowRect(GetDlgItem(settingsList,autoUpdateId),&lastAtBottom);
  if(firstAtTop.top-firstAtBottom.top!=bottom||lastAtTop.top-lastAtBottom.top!=bottom)return 189;
  layoutBefore=settingsLayoutCount;
  for(int i=0;i<4;++i) {
   SendMessageW(settings,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(-WHEEL_DELTA)),0);
   SendMessageW(settingsList,WM_VSCROLL,SB_LINEDOWN,0);
  }
  if(bottom<=0||settingsScroll!=bottom||layoutBefore!=settingsLayoutCount)return 123;
  SendMessageW(settingsList,WM_VSCROLL,SB_TOP,0);
  HWND languageCombo=GetDlgItem(settingsList,languageId);
  LRESULT previousLanguageRow=SendMessageW(languageCombo,CB_GETCURSEL,0,0);
  SendMessageW(languageCombo,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(-WHEEL_DELTA)),0);
  if(settingsScroll<=0||SendMessageW(languageCombo,CB_GETCURSEL,0,0)!=previousLanguageRow)return 81;
  SendMessageW(languageCombo,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
  if(settingsScroll!=0||SendMessageW(languageCombo,CB_GETCURSEL,0,0)!=previousLanguageRow)return 82;
  SendMessageW(settingsList,WM_COMMAND,MAKEWPARAM(110,EN_SETFOCUS),
   reinterpret_cast<LPARAM>(GetDlgItem(settingsList,110)));
  GetWindowRect(GetDlgItem(settingsList,110),&field);
  MapWindowPoints(nullptr,settingsList,reinterpret_cast<POINT*>(&field),2);
  if(settingsScroll<=0||field.top<0||field.bottom>area.bottom)result=9;

  SendMessageW(settingsList,WM_VSCROLL,SB_TOP,0);
  HWND edit=GetDlgItem(settingsList,101);
  SendMessageW(edit,EM_SETSEL,0,-1);
  MSG input{edit,WM_CHAR,L'3',1};
  if(!IsDialogMessageW(settings,&input))DispatchMessageW(&input);
  input.wParam=L'7';
  if(!IsDialogMessageW(settings,&input))DispatchMessageW(&input);
  for(wchar_t rejected:{L'.',L'-',L'a',L'１'}) {
   input.wParam=rejected;
   DispatchMessageW(&input);
  }
  wchar_t entered[8]{};
  GetWindowTextW(edit,entered,8);
  if(wcscmp(entered,L"37")!=0)result=8;
  SetDlgItemTextW(settingsList,102,L"47");
  SetDlgItemTextW(settingsList,107,L"3");
  SetDlgItemTextW(settingsList,107,L"2.350");
  wchar_t fadeInValue[8]{};
  GetDlgItemTextW(settingsList,107,fadeInValue,8);
  if(wcscmp(fadeInValue,L"3"))return 63;
  SetDlgItemTextW(settingsList,110,L"0");
  SetDlgItemTextW(settingsList,111,L"61");
  toggleAdvanced(false);
  SendMessageW(settings,WM_COMMAND,IDOK,0);
  if(!settingsAdvanced||!visibleStyle(111)||cfg.toastHold!=savedConfig.toastHold)return 64;
  SetDlgItemTextW(settingsList,111,L"9");
  SetDlgItemTextW(settingsList,maxDelayId,L"25");
  toggleAdvanced(false);
  if(visibleStyle(111)||!visibleStyle(104)||settingsAdvanced)return 65;
  SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_CHECKED,0);
  SendMessageW(settings,WM_COMMAND,MAKEWPARAM(switchStartupId,BN_CLICKED),0);
  SendDlgItemMessageW(settingsList,loginNoticeId,BM_SETCHECK,BST_CHECKED,0);
  SendDlgItemMessageW(settingsList,autoUpdateId,BM_SETCHECK,BST_CHECKED,0);
  SendMessageW(settings,WM_COMMAND,IDOK,0);
  wchar_t status[16]{};
  GetDlgItemTextW(settings,IDOK,status,16);
  if(settings!=originalSettings||!IsWindow(originalSettings)||wcscmp(status,tr(Text::Saved))!=0)result=5;
  SendMessageW(settings,WM_TIMER,saveFeedbackTimer,0);
  GetDlgItemTextW(settings,IDOK,status,16);
  if(wcscmp(status,tr(Text::Saved)))result=59;
  ULONGLONG timeout=saveFeedbackUntil+1500;
  while(wcscmp(status,tr(Text::SaveSettings))&&now()<timeout) {
   MSG timerMessage{};
   if(PeekMessageW(&timerMessage,settings,WM_TIMER,WM_TIMER,PM_REMOVE))
    DispatchMessageW(&timerMessage);
   else Sleep(10);
   GetDlgItemTextW(settings,IDOK,status,16);
  }
  if(wcscmp(status,tr(Text::SaveSettings))||now()<saveFeedbackUntil)result=60;
  if(readStartupTarget()!=executablePath)result=12;
  cfg=Config{};
  readConfig();
  readHistory();
  if(cfg.work!=37||cfg.rest!=47||cfg.fadeIn!=3000||cfg.toastOut!=0||cfg.toastHold!=9||cfg.maxDelay!=25||!cfg.loginNotice||!cfg.autoCheckUpdates||cfg.language!=selectedLanguage||
   breakResults()!=originalHistory+L"01")result=6;
  DWORD originalCheckDay=cfg.nextUpdateCheckDay;
  if(!originalCheckDay)return 176;
  scheduledUpdateCheck=true;
  showUpdateResult({});
  readConfig();
  if(scheduledUpdateCheck||!failedUpdateDay||cfg.nextUpdateCheckDay!=originalCheckDay)return 176;
  scheduledUpdateCheck=true;
  showUpdateResult({updates::Status::NoRelease});
  DWORD persistedCheckDay=cfg.nextUpdateCheckDay;
  readConfig();
  if(scheduledUpdateCheck||failedUpdateDay||persistedCheckDay<=originalCheckDay||cfg.nextUpdateCheckDay!=persistedCheckDay)return 176;
  if(settings)DestroyWindow(settings);
  settings=createSettingsWindow();
  if(!settings||settingsAdvanced||SendDlgItemMessageW(settingsList,startupId,BM_GETCHECK,0,0)!=BST_CHECKED)result=13;
  if(settings) {
   originalSettings=settings;
   SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_UNCHECKED,0);
   SendMessageW(settings,WM_COMMAND,IDOK,0);
   if(settings!=originalSettings||!readStartupTarget().empty())result=14;
   SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_CHECKED,0);
   SendMessageW(settings,WM_COMMAND,IDOK,0);
   if(!startupTargetsThisCopy(readStartupTarget()))return 74;
   SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_UNCHECKED,0);
   SendMessageW(settings,WM_COMMAND,IDOK,0);
   if(!readStartupTarget().empty())return 14;
   SendDlgItemMessageW(settingsList,missedNoticeId,BM_SETCHECK,BST_UNCHECKED,0);
   SendMessageW(settings,WM_COMMAND,IDOK,0);
   readConfig();
   if(cfg.missedNotice)return 119;
   SendDlgItemMessageW(settingsList,missedNoticeId,BM_SETCHECK,BST_CHECKED,0);
   SendMessageW(settings,WM_COMMAND,IDOK,0);
   setAdvancedSettings(settings,false);
   HWND languageDraft=GetDlgItem(settingsList,languageId);
   LRESULT draftRow=(SendMessageW(languageDraft,CB_GETCURSEL,0,0)+1)%SendMessageW(languageDraft,CB_GETCOUNT,0,0);
   SendMessageW(languageDraft,CB_SETCURSEL,WPARAM(draftRow),0);
   if(!(GetWindowLongPtrW(GetDlgItem(settings,defaultsId),GWL_STYLE)&WS_VISIBLE))return 114;
   unsigned beforeDefaults=settingsLayoutCount;
   SendDlgItemMessageW(settingsList,autoUpdateId,BM_SETCHECK,BST_UNCHECKED,0);
   SendMessageW(settings,WM_COMMAND,MAKEWPARAM(defaultsId,BN_CLICKED),0);
   if(SendMessageW(languageDraft,CB_GETCURSEL,0,0)!=draftRow||settingsLayoutCount!=beforeDefaults+1||
    !settingsChecked(autoUpdateId))return 114;
   int defaultWork=0;
   if(!readField(fields[0],defaultWork)||defaultWork!=30||cfg.work!=37||!settingsChanged())result=100;
  }
  writeStartupTarget(L"");
 }
 showTestWindow(settings);
 if(!testWindow)return 155;
 Config toastDraft=cfg, maskDraft=cfg;
 toastDraft.toastIn=3000;
 toastDraft.toastHold=10;
 toastDraft.toastOut=0;
 toastDraft.opacity=71;
 maskDraft.fadeIn=2000;
 maskDraft.fadeOut=0;
 maskDraft.opacity=62;
 if(!isWorking())return 127;
 showToast(NoticeKind::Test,toastDraft);
 HWND concurrentToast=toast;
 startRest(RestKind::Test,maskDraft);
 if(!concurrentToast||toast!=concurrentToast||masks.empty()||phase!=Phase::FadeIn||
  !maskFrameAt||!toastFrameAt||armedFrameAt!=std::min(maskFrameAt,toastFrameAt)||
  maskOptions().opacity!=62||toastOptions().opacity!=71)return 128;
 // Fire only the mask's deadline while the notice is still fading in.
 ULONGLONG frozenToastFrame=now()+1000;
 toastFrameAt=frozenToastFrame;
 maskFrameAt=now();
 animationStart=now()-maskDraft.fadeIn;
 dispatchAnimations(true);
 if(phase!=Phase::Rest||maskFrameAt||toastFrameAt!=frozenToastFrame||armedFrameAt!=toastFrameAt||
  toast!=concurrentToast||!armed||toastVisibility!=0)return 129;
 dismissToast(concurrentToast);
 if(toast||toastFrameAt||masks.empty()||phase!=Phase::Rest)return 130;
 // Start a notice through Settings while a mask is already active.
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(toastTestId,BN_CLICKED),0);
 if(!toast||!isNoticeTest()||masks.empty()||maskOptions().opacity!=62)return 131;
 concurrentToast=toast;
 beginExit(now());
 if(!masks.empty()||toast!=concurrentToast||!toastFrameAt||maskFrameAt)return 132;
 destroyToast();
 const auto flowHistory=breakResults();
 const auto flowDeadline=nextRestAt();
 Config flowDraft=cfg;
 flowDraft.preview=60;
 flowDraft.fadeIn=flowDraft.fadeOut=0;
 SetDlgItemTextW(settingsList,104,L"60");
 SetDlgItemTextW(settingsList,107,L"4");
 SetDlgItemTextW(settingsList,108,L"0");
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(flowTestId,BN_CLICKED),0);
 if(testFlow!=TestFlow::Mask||noticeKind!=NoticeKind::Test||toastLeadMs!=3000)return 147;
 advanceTestFlow();
 if(testFlow!=TestFlow::ActiveMask||masks.empty()||!isMaskTest()||
  maskOptions().fadeIn!=4000||maskOptions().rest!=8||cfg.fadeIn==4000)return 148;
 animateMask(restStart+4000);
 beginExit(restStart+5000);
 if(testFlow!=TestFlow::None||noticeKind!=NoticeKind::MissedTest||breakResults()!=flowHistory||nextRestAt()!=flowDeadline)return 149;
 startTestFlow(TestFlow::FullscreenResume,flowDraft);
 if(noticeKind!=NoticeKind::DeferredTest||testFlow!=TestFlow::FullscreenResume)return 150;
 advanceTestFlow();
 if(toast||testFlow!=TestFlow::ActiveMask||masks.empty()||!isMaskTest())return 151;
 finishRest();
 startTestFlow(TestFlow::FullscreenTimeout,flowDraft);
 advanceTestFlow();
 if(testFlow!=TestFlow::None||noticeKind!=NoticeKind::MissedTest||!masks.empty()||
  breakResults()!=flowHistory||nextRestAt()!=flowDeadline)return 152;
 const auto eyeStartBeforeTest=eyeUseStart, eyeMsBeforeTest=eyeUseMs;
 SetDlgItemTextW(settingsList,105,L"180");
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(idleFlowTestId,BN_CLICKED),0);
 if(testFlow!=TestFlow::IdleActive||noticeKind!=NoticeKind::IdleTest||!toast||
  !activityInputRegistered||idleLatched||toastFadeOutAt||flowConfig.mouse!=180)return 168;
 animateToast(now()+60000);
 dismissToast(toast);
 testPointer.anchor={0,0};
 testPointer.dpi=96;
 POINT atTestDistance{180,0};
 handleActivity(false,&atTestDistance);
 if(!toast||toastFadeOutAt)return 168;
 POINT overTestDistance{181,0};
 handleActivity(false,&overTestDistance);
 if(testFlow!=TestFlow::None||noticeKind!=NoticeKind::RestartedTest||!toastFadeOutAt||
  !activityInputRegistered||idleLatched||nextRestAt()!=flowDeadline||breakResults()!=flowHistory||
  eyeUseStart!=eyeStartBeforeTest||eyeUseMs!=eyeMsBeforeTest)return 169;
 SendMessageW(testWindow,WM_COMMAND,MAKEWPARAM(idleFlowTestId,BN_CLICKED),0);
 advanceTestFlow();
 cancelTestFlow();
 if(toast||!activityInputRegistered||testFlow!=TestFlow::None||nextRestAt()!=flowDeadline)return 169;
 SetDlgItemTextW(settingsList,105,std::to_wstring(cfg.mouse).c_str());
 destroyToast();
 cfg.fullscreen=false;
 cfg.preview=0;
 cfg.fadeIn=0;
 cfg.idle=240;
 resetWork();
 scheduledRestAt=now();
 startRest(RestKind::Test,flowDraft);
 heartbeat();
 if(phase!=Phase::Rest||restKind!=RestKind::Scheduled||isMaskTest()||breakResults()!=flowHistory)
  return 156;
 finishRest();
 struct {GUID setting; DWORD size, state;} display{sessionDisplayStatus,sizeof(DWORD),0};
 auto sendDisplayState=[&] {
  SendMessageW(host,WM_POWERBROADCAST,PBT_POWERSETTINGCHANGE,reinterpret_cast<LPARAM>(&display));
 };
 sendDisplayState();
 const auto awayTick=sessionAwayTick;
 SendMessageW(host,WM_WTSSESSION_CHANGE,WTS_SESSION_LOCK,0);
 display.state=1;
 sendDisplayState();
 if(displayOff||!locked||!awayTick||sessionAwayTick!=awayTick||eyeUseStart)return 164;
 SendMessageW(host,WM_POWERBROADCAST,PBT_APMSUSPEND,0);
 SendMessageW(host,WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);
 if(suspended||sessionAwayTick!=awayTick||eyeUseStart)return 164;
 SendMessageW(host,WM_WTSSESSION_CHANGE,WTS_SESSION_UNLOCK,0);
 if(locked||sessionAwayTick||!eyeUseStart)return 164;
 workPointer.anchor={0,0};
 workPointer.dpi=96;
 const ULONGLONG beforeSmallMove=lastActivityAt;
 POINT smallMove{cfg.mouse,0};
 handleActivity(false,&smallMove);
 if(lastActivityAt!=beforeSmallMove)return 166;
 cfg.toastIn=cfg.toastOut=0;
 scheduleRest(now(),idleLimitMs());
 if(!idleLatched||!activityInputRegistered||!toast||noticeKind!=NoticeKind::Idle||toastFadeOutAt||eyeUseStart)return 166;
 animateToast(now()+60000);
 dismissToast(toast);
 handleActivity(false,&smallMove);
 if(!toast||!idleLatched)return 166;
 ULONGLONG beforeInput=now();
 POINT enoughMovement{cfg.mouse+1,0};
 handleActivity(false,&enoughMovement);
 if(toast||idleLatched||!activityInputRegistered||eyeUseStart<beforeInput||
  nextRestAt()!=eyeUseStart+workIntervalMs()||lastActivityAt!=eyeUseStart)return 167;
 // Re-registering input after an update must preserve the restored activity clock.
 setActivityInput(false);
 lastActivityAt=1234;
 refreshWorkTimer();
 if(lastActivityAt!=1234||!watchingActivity)return 190;
 cfg.fullscreenIdleExempt=false;
 cfg.idle=1;
 auto inputTime=now();
 if(inputTime>idleLimitMs()) {
  lastActivityAt=inputTime-idleLimitMs();
  scheduledRestAt=inputTime+5000;
  cfg.preview=0;
  eyeUseStart=lastActivityAt;
  handleActivity(true,nullptr);
  if(nextRestAt()!=lastActivityAt+workIntervalMs()||eyeUseStart!=lastActivityAt||idleLatched)return 191;
 }
 // Process the outbound point even when the next message has already returned to the anchor.
 workPointer.anchor={0,0};
 workPointer.dpi=96;
 POINT beyond{cfg.mouse+1,0}, back{0,0};
 handleActivity(false,&beyond);
 if(workPointer.anchor.x!=beyond.x)return 192;
 handleActivity(false,&back);
 if(workPointer.anchor.x!=0)return 192;
 HWND settingsToClose=settings;
 HWND testsToClose=testWindow;
 SendMessageW(settings,WM_SYSCOMMAND,SC_CLOSE,0);
 if(settings||testWindow||IsWindow(settingsToClose)||IsWindow(testsToClose))return 140;
 if(mask)DestroyWindow(mask);
 DestroyWindow(host);
 return result;
}
