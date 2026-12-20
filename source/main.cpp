#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WINVER 0x0A00
#ifdef _WIN32_WINNT
#undef _WIN32_WINNT
#endif
#define _WIN32_WINNT 0x0A00
#define NTDDI_VERSION 0x0A000003
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <wtsapi32.h>
#include <commctrl.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <climits>
#include <cstdio>
#include <iterator>
#include <new>
#include <string>
#include <vector>
#include "localization.h"
#include "update-install.h"

// Screen Interlude is portable. Network requests run off the UI thread.
constexpr UINT TRAY=WM_APP+1;
constexpr UINT CHECK_FULLSCREEN=WM_APP+2;
constexpr UINT UPDATE_RESULT=WM_APP+3;
constexpr UINT UPDATE_DOWNLOADED=WM_APP+4;
constexpr UINT HEARTBEAT=1, ANIMATE=2, TEST_FLOW=4, AUTO_UPDATE=5, APPLY_UPDATE=6, UPDATE_CLEANUP=7;
#ifdef EYEREST_DIAGNOSTICS
constexpr UINT BENCHMARK_END=3;
unsigned heartbeatCount=0, settingsLayoutCount=0;
unsigned partialTextUpdates=0;
bool testMode=false;
#else
constexpr bool testMode=false;
#endif
constexpr UINT animationFps=60;
constexpr size_t breakHistoryLimit=20;
constexpr COLORREF maskTextColor=RGB(255,255,255);
constexpr Text breakPrompts[]={
 Text::PromptStand,Text::PromptDrink,Text::PromptBathroom,Text::PromptDistance,
 Text::PromptStretch,Text::PromptWalk,Text::PromptShoulders,Text::PromptEyes,
 Text::PromptWrists,Text::PromptWindow
};
constexpr size_t promptCount=sizeof(breakPrompts)/sizeof(breakPrompts[0]);
struct Config {
 int work=30, rest=60, idle=10, preview=60, mouse=100, opacity=80;
 int fadeIn=10000, fadeOut=2000, toastIn=2000, toastOut=1000, toastHold=5;
 int maxDelay=10;
 bool fullscreen=true, missedNotice=true, loginNotice=false, fullscreenIdleExempt=true;
 bool autoCheckUpdates=true;
 DWORD nextUpdateCheckDay=0;
 Language language=Language::English;
} cfg;
Config maskTestConfig, noticeTestConfig;

const wchar_t* tr(Text id,Language language=cfg.language) {
 const auto& table=language==Language::SimplifiedChinese?chineseText:englishText;
 return table[static_cast<size_t>(id)];
}

std::wstring appCaption(Text part,Language language=cfg.language) {
 return std::wstring(tr(Text::AppName,language))+(part==Text::Settings?L" ":L" · ")+tr(part,language);
}

enum class FieldGroup { Rest, Preview, Display, Other, Running, About };
struct Field {
 const wchar_t* key;
 Text label,help;
 int id;
 int Config::* member;
 int min, max;
 bool advanced=false;
 int unit=1;
 FieldGroup group=FieldGroup::Rest;
};
constexpr int maxDelayId=112, fullscreenIdleId=113, idleIndex=2;
constexpr Field fields[]={
 {L"WorkMinutes",Text::WorkMinutes,Text::WorkMinutesHelp,101,&Config::work,2,240},
 {L"RestSeconds",Text::RestSeconds,Text::RestSecondsHelp,102,&Config::rest,1,3600},
 {L"IdleResetMinutes",Text::IdleResetMinutes,Text::IdleResetMinutesHelp,103,&Config::idle,1,239,true},
 {L"MouseDistanceDIP",Text::MouseDistance,Text::MouseDistanceHelp,105,&Config::mouse,10,2000,true,1,FieldGroup::Other},
 {L"PreviewSeconds",Text::PreviewSeconds,Text::PreviewSecondsHelp,104,&Config::preview,0,300,false,1,FieldGroup::Preview},
 {L"OpacityPercent",Text::Opacity,Text::OpacityHelp,106,&Config::opacity,10,100,true,1,FieldGroup::Display},
 {L"FadeInMilliseconds",Text::FadeIn,Text::FadeInHelp,107,&Config::fadeIn,0,30,true,1000,FieldGroup::Display},
 {L"FadeOutMilliseconds",Text::FadeOut,Text::FadeOutHelp,108,&Config::fadeOut,0,30,true,1000,FieldGroup::Display},
 {L"ToastInMilliseconds",Text::ToastIn,Text::ToastInHelp,109,&Config::toastIn,0,5,true,1000,FieldGroup::Display},
 {L"ToastHoldSeconds",Text::ToastHold,Text::ToastHoldHelp,111,&Config::toastHold,0,60,true,1,FieldGroup::Display},
 {L"ToastOutMilliseconds",Text::ToastOut,Text::ToastOutHelp,110,&Config::toastOut,0,5,true,1000,FieldGroup::Display},
 {L"FullscreenMaxDelayMinutes",Text::MaxDelay,Text::MaxDelayHelp,maxDelayId,&Config::maxDelay,1,240}
};
constexpr int fieldCount=sizeof(fields)/sizeof(fields[0]);
constexpr int maxDelayIndex=fieldCount-1;
static_assert(fields[maxDelayIndex].id==maxDelayId);

enum class Phase { Work, Preview, FadeIn, Rest, FadeOut };
enum class RestKind { Scheduled, Manual, Test };
enum class NoticeKind { Regular, Deferred, Missed, Started, Idle, Test, DeferredTest, MissedTest, IdleTest, RestartedTest };
enum class TestFlow { None, Preview, Mask, FullscreenResume, FullscreenTimeout, ActiveMask, IdleActive };
TestFlow testFlow=TestFlow::None;
Config flowConfig;
Phase phase=Phase::Work, phaseBeforeRest=Phase::Work;
RestKind restKind=RestKind::Scheduled;
bool isMaskTest() {return restKind==RestKind::Test;}
HWND host=nullptr, settings=nullptr, previous=nullptr, historyWindow=nullptr, testWindow=nullptr;
HANDLE animationTimer=nullptr;
bool animationPending=false, dispatchingAnimations=false;
ULONGLONG maskFrameAt=0, toastFrameAt=0, armedFrameAt=0;
UINT inputDpi=96;
struct Overlay {
 HWND background=nullptr, text=nullptr;
 HDC textDC=nullptr;
 HBITMAP textBitmap=nullptr;
 HFONT clockFont=nullptr;
 DWORD* pixels=nullptr;
 int shownBackground=-1, shownText=-1;
 SIZE size{};
 POINT position{};
 UINT textDpi=0;
 int clockCenter=0;
 RECT clockRect{};
};
std::vector<Overlay> masks;
Overlay toastOverlay;
HWND& toast=toastOverlay.background;
std::wstring ini, historyPath, executablePath;
struct BreakRecord {
 bool completed;
 ULONGLONG timestamp=0, duration=0;
};
std::vector<BreakRecord> breakHistory;
ULONGLONG restWallStart=0;
bool historyDirty=false;
size_t currentPrompt=promptCount-1;
ULONGLONG scheduledRestAt=0, previewRestAt=0, restAtBeforeManual=0;
bool preserveRestDeadline=false;
ULONGLONG restStart=0, animationStart=0, toastStart=0, toastFadeOutAt=0, restClockSecond=0;
bool armed=false, succeeded=false, idleLatched=false, locked=false, suspended=false;
bool displayOff=false, sessionUnlocked=false;
ULONGLONG sessionAwayTick=0, sessionAwayClock=0;
HPOWERNOTIFY displayNotification=nullptr;
constexpr GUID sessionDisplayStatus{0x2b84c20e,0xad23,0x4ddf,{0x93,0xdb,0x05,0xff,0xbd,0x7e,0xfc,0xa5}};
bool sessionUnavailable() {return locked||suspended||displayOff;}
bool inputRegistered=false, watchingActivity=false, activityInputRegistered=false;
ULONGLONG lastActivityAt=0;
DWORD fallbackInputStamp=0;
NoticeKind noticeKind=NoticeKind::Regular;
bool isNoticeTest() {return noticeKind>=NoticeKind::Test;}
bool isDeferredNotice() {return noticeKind==NoticeKind::Deferred||noticeKind==NoticeKind::DeferredTest;}
bool isMissedNotice() {return noticeKind==NoticeKind::Missed||noticeKind==NoticeKind::MissedTest;}
bool isIdleNotice(NoticeKind kind) {return kind==NoticeKind::Idle||kind==NoticeKind::IdleTest;}
ULONGLONG fullscreenDeferredAt=0, pauseStarted=0;
bool fullscreenWaiting=false, fullscreenIdleActive=false;
ULONGLONG eyeUseStart=0, eyeUseMs=0;
unsigned missedBreaks=0, noticeEyeUseSeconds=0;
ULONGLONG toastLeadMs=0;
unsigned toastEyeUseSeconds=0, toastMissedCount=0;
HWINEVENTHOOK foregroundWatch=nullptr, boundsWatch=nullptr;
HWND watchedWindow=nullptr;
bool fullscreenCheckQueued=false, watchInstallFullscreen=false;
void requestInstallRetry();
const Config& maskOptions() { return isMaskTest()?maskTestConfig:cfg; }
const Config& toastOptions() { return isNoticeTest()?noticeTestConfig:cfg; }
bool down[256]={}; POINT origin{};
double maskVisibility=0, exitVisibility=0, toastVisibility=0, toastExitVisibility=1;
HINSTANCE instance;
HICON appIcon() {
 HICON icon=LoadIconW(instance,MAKEINTRESOURCEW(pauseStarted?2:1));
 return icon?icon:LoadIconW(nullptr,IDI_APPLICATION);
}

void updateWindowIcon(HWND window) {
 if(!window)return;
 HICON icon=appIcon();
 SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));
 SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon));
}

ULONGLONG now() {
 using PreciseClock=void (WINAPI*)(PULONGLONG);
 static const auto precise=reinterpret_cast<PreciseClock>(
  GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"QueryUnbiasedInterruptTimePrecise"));
 ULONGLONG t=0;
 if(precise)precise(&t);
 else QueryUnbiasedInterruptTime(&t);
 return t/10000;
}
void beginEyeUse(ULONGLONG t) {
 if(!eyeUseStart&&!pauseStarted&&!sessionUnavailable()&&!sessionAwayTick&&!idleLatched)eyeUseStart=t;
}

void endEyeUse(ULONGLONG t) {
 if(eyeUseStart&&t>eyeUseStart)
  eyeUseMs=std::min(ULONGLONG(INT_MAX)*1000,eyeUseMs+(t-eyeUseStart));
 eyeUseStart=0;
}

void armAnimationTimer() {
 if(!host||dispatchingAnimations)return;
 ULONGLONG next=maskFrameAt&&toastFrameAt?std::min(maskFrameAt,toastFrameAt):std::max(maskFrameAt,toastFrameAt);
 if(next==armedFrameAt)return;
 if(armedFrameAt&&!animationPending)KillTimer(host,ANIMATE);
 armedFrameAt=next;
 if(!next) {
  if(animationPending)CancelWaitableTimer(animationTimer);
  animationPending=false;
  return;
 }
 ULONGLONG t=now();
 UINT delay=UINT(next>t?next-t:1);
 if(animationTimer) {
  LARGE_INTEGER due{};
  due.QuadPart=-LONGLONG(delay)*10000;
  animationPending=SetWaitableTimer(animationTimer,&due,0,nullptr,nullptr,FALSE)!=0;
  if(animationPending)return;
  CancelWaitableTimer(animationTimer);
 }
 SetTimer(host,ANIMATE,delay,nullptr);
}

double progress(ULONGLONG elapsed,int duration) { return duration<=0?1.0:std::min(1.0,double(elapsed)/duration); }
double ease(double x) { return x*x*(3-2*x); }
BYTE alpha(double opacity) {
 return BYTE(std::lround(std::clamp(opacity,0.0,1.0)*255));
}
BYTE backgroundAlpha(double fraction,int percent) {
 return std::max(BYTE(1),alpha(percent/100.0*fraction));
}

struct Fade {
 int duration, opacity;
 double peak=1;
 bool entering=true;

 double fraction(ULONGLONG elapsed) const {
  double eased=ease(progress(elapsed,duration));
  return entering?eased:peak*(1-eased);
 }
};

ULONGLONG nextFadeFrame(ULONGLONG elapsed,const Fade& fade,double shown) {
 // Keep the same 60 Hz sample grid, skipping positions that draw identical alpha.
 BYTE text=alpha(shown), background=backgroundAlpha(shown,fade.opacity);
 ULONGLONG frame=elapsed*animationFps/1000+1;
 for(;;++frame) {
  ULONGLONG deadline=(frame*1000+animationFps-1)/animationFps;
  if(deadline>=ULONGLONG(fade.duration))return fade.duration;
  double fraction=fade.fraction(deadline);
  if(alpha(fraction)!=text||backgroundAlpha(fraction,fade.opacity)!=background)return deadline;
 }
}

void scheduleFrame(ULONGLONG& slot,ULONGLONG start,const Fade& fade,double shown) {
 ULONGLONG t=now(), elapsed=t>=start?t-start:0;
 slot=std::max(t+1,start+nextFadeFrame(elapsed,fade,shown));
 armAnimationTimer();
}

UINT restTickDelay(ULONGLONG elapsed,ULONGLONG displayedSecond) {
 ULONGLONG next=(displayedSecond+1)*1000;
 return elapsed>=next?1:UINT(next-elapsed);
}

bool passedMouseDistance(POINT a,POINT b,int dip,UINT dpi) {
 double x=double(a.x)-b.x,y=double(a.y)-b.y,r=double(dip)*dpi/96.0;
 return x*x+y*y>r*r;
}

struct ActivityPointer {
 POINT anchor{};
 HMONITOR monitor=nullptr;
 UINT dpi=96;

 void reset(POINT point) {
  anchor=point;
  HMONITOR next=MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST);
  if(next==monitor)return;
  monitor=next;
  DEVICE_SCALE_FACTOR factor=SCALE_100_PERCENT;
  dpi=SUCCEEDED(GetScaleFactorForMonitor(monitor,&factor))?UINT(MulDiv(96,int(factor),100)):96;
 }
 void reset() {
  POINT cursor{};
  if(GetCursorPos(&cursor))reset(cursor);
 }
 bool passedDistance(POINT point,int distance) const {return passedMouseDistance(anchor,point,distance,dpi);}
};
ActivityPointer workPointer, testPointer;

bool isMask(HWND w) {
 return std::any_of(masks.begin(),masks.end(),[w](const Overlay& mask) {
  return mask.background==w||mask.text==w;
 });
}
UINT dpiOf(HWND w) { UINT n=GetDpiForWindow(w); return n?n:96; }
int scale(HWND w,int x) { return MulDiv(x,dpiOf(w),96); }
void formatRestClock(wchar_t (&text)[64],ULONGLONG elapsed,int target) {
 swprintf(text,std::size(text),L"%02llu:%02llu  /  %02d:%02d",
  elapsed/60,elapsed%60,target/60,target%60);
}
LOGFONTW systemUiFont{};

void readSystemFont() {
 NONCLIENTMETRICSW metrics{sizeof(metrics)};
 if(SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,96)) {
  systemUiFont=metrics.lfMessageFont;
 } else if(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0)) {
  systemUiFont=metrics.lfMessageFont;
  UINT dpi=GetDpiForSystem();
  if(dpi)systemUiFont.lfHeight=MulDiv(systemUiFont.lfHeight,96,dpi);
 } else {
  GetObjectW(GetStockObject(DEFAULT_GUI_FONT),sizeof(systemUiFont),&systemUiFont);
 }
}

HFONT fontAtDpi(UINT dpi,int size,int weight,DWORD quality) {
 LOGFONTW face=systemUiFont;
 face.lfHeight=-MulDiv(size,dpi,96);
 face.lfWidth=0;
 face.lfWeight=weight;
 face.lfQuality=BYTE(quality);
 return CreateFontIndirectW(&face);
}
HFONT font(HWND w,int size,int weight=FW_NORMAL,DWORD quality=CLEARTYPE_QUALITY) {
 return fontAtDpi(dpiOf(w),size,weight,quality);
}
void drawTextLine(HDC dc,RECT rect,const wchar_t* text,HFONT face,COLORREF color,UINT flags) {
 HGDIOBJ old=face?SelectObject(dc,face):nullptr;
 SetBkMode(dc,TRANSPARENT);
 SetTextColor(dc,color);
 DrawTextW(dc,text,-1,&rect,flags);
 if(old&&old!=HGDI_ERROR)SelectObject(dc,old);
}
void textLine(HWND w,HDC dc,RECT r,const wchar_t* text,int size,COLORREF color,int weight,UINT flags,DWORD quality) {
 HFONT f=font(w,size,weight,quality);
 drawTextLine(dc,r,text,f,color,flags);
 if(f)DeleteObject(f);
}
ULONGLONG workIntervalMs() {
 return ULONGLONG(cfg.work)*60000;
}

ULONGLONG previewLeadMs(const Config& options=cfg) {
 return std::min(ULONGLONG(options.work)*60000,ULONGLONG(options.preview)*1000);
}

ULONGLONG nextRestAt() {
 return previewRestAt&&!preserveRestDeadline?previewRestAt:scheduledRestAt;
}

bool rawInput(bool on);
void dismissToast(HWND w);
void handleActivity(bool key,const POINT* cursor);
constexpr UINT activityPollMs=250;

void setActivityInput(bool enabled) {
 if(enabled==watchingActivity)return;
 if(enabled) {
  if(!host)return;
  watchingActivity=true;
  activityInputRegistered=rawInput(true);
  workPointer.reset();
  if(!activityInputRegistered) {
   LASTINPUTINFO input{sizeof(input)};
   if(GetLastInputInfo(&input))fallbackInputStamp=input.dwTime;
  }
 } else {
  if(activityInputRegistered)rawInput(false);
  watchingActivity=activityInputRegistered=false;
 }
}

void pollActivity() {
 POINT cursor{};
 bool haveCursor=GetCursorPos(&cursor)!=0;
 bool key=false;
 LASTINPUTINFO input{sizeof(input)};
 if(GetLastInputInfo(&input)&&input.dwTime!=fallbackInputStamp) {
  fallbackInputStamp=input.dwTime;
  // The input timestamp may have changed due to the mouse. Require a keyboard key here.
  for(int vk=VK_BACK;vk<255&&!key;++vk)key=(GetAsyncKeyState(vk)&0x8000)!=0;
 }
 handleActivity(key,haveCursor?&cursor:nullptr);
}

void resetWork(ULONGLONG t=now()) {
 scheduledRestAt=t+workIntervalMs();
 previewRestAt=0;
 if(idleLatched) {
  idleLatched=false;
  if(noticeKind==NoticeKind::Idle)dismissToast(toast);
 }
 preserveRestDeadline=false;
 fullscreenDeferredAt=0;
 fullscreenWaiting=false;
 if(pauseStarted)pauseStarted=t;
}

void refreshWorkTimer() {
 requestInstallRetry();
 if(!host||sessionUnavailable()||pauseStarted||(phase!=Phase::Work&&phase!=Phase::Preview))return;
 setActivityInput(true);
 if(sessionAwayTick&&activityInputRegistered)KillTimer(host,HEARTBEAT);
 else SetTimer(host,HEARTBEAT,1,nullptr);
}

void stopFullscreenWatch() {
 if(boundsWatch)UnhookWinEvent(boundsWatch);
 if(foregroundWatch)UnhookWinEvent(foregroundWatch);
 boundsWatch=foregroundWatch=nullptr;
 watchedWindow=nullptr;
}

void CALLBACK fullscreenEvent(HWINEVENTHOOK hook,DWORD,HWND window,LONG object,LONG child,DWORD,DWORD) {
 if(hook!=foregroundWatch&&(hook!=boundsWatch||window!=watchedWindow||
  object!=OBJID_WINDOW||child!=CHILDID_SELF))return;
 if(host&&!fullscreenCheckQueued)fullscreenCheckQueued=PostMessageW(host,CHECK_FULLSCREEN,0,0)!=0;
}

std::wstring durationText(ULONGLONG seconds,Language language) {
 std::wstring text;
 if(seconds>=60)text=std::to_wstring(seconds/60)+tr(Text::MinuteUnit,language);
 if(seconds%60||text.empty()) {
  if(!text.empty())text+=L" ";
  text+=std::to_wstring(seconds%60)+tr(Text::SecondUnit,language);
 }
 return text;
}

std::wstring previewCountdown(ULONGLONG remainingMs,Language language=cfg.language) {
 ULONGLONG seconds=(remainingMs+999)/1000;
 if(!seconds)return tr(Text::BreakSoon,language);
 std::wstring text=durationText(seconds,language);
 wchar_t label[96]{};
 swprintf(label,96,tr(Text::BreakIn,language),text.c_str());
 return label;
}

const wchar_t* breakPrompt(Language language=cfg.language) {return tr(breakPrompts[currentPrompt],language);}

void advancePrompt() {
 currentPrompt=(currentPrompt+1)%promptCount;
}

bool breakCompleted(const BreakRecord& record) {return record.completed;}

size_t completedBreaks() {
 return std::count_if(breakHistory.begin(),breakHistory.end(),breakCompleted);
}

std::wstring breakResults() {
 std::wstring result;
 for(const BreakRecord& record:breakHistory)result+=record.completed?L'1':L'0';
 return result;
}

ULONGLONG wallTime() {
 FILETIME time{};
 GetSystemTimeAsFileTime(&time);
 return (ULONGLONG(time.dwHighDateTime)<<32)|time.dwLowDateTime;
}

int healthPercent(size_t completed,size_t total) {
 return total?int((100*completed+total/2)/total):0;
}

std::wstring healthText(Language language=cfg.language) {
 size_t total=breakHistory.size();
 if(!total)return tr(Text::NoHistory,language);
 size_t completed=completedBreaks();
 wchar_t label[96]{};
 swprintf(label,96,tr(Text::Health,language),healthPercent(completed,total),unsigned(completed),unsigned(total));
 return label;
}

COLORREF healthColor(int percentage) {
 if(percentage<60)return RGB(236,96,96);
 if(percentage<80)return RGB(240,194,82);
 return RGB(111,210,160);
}

void readConfig() {
 Config defaults;
 for(const Field& f:fields) {
  int value=int(GetPrivateProfileIntW(L"EyeRest",f.key,defaults.*f.member,ini.c_str()));
  value=std::clamp(value,f.min*f.unit,f.max*f.unit);
  // Earlier versions could save fractional seconds using the same millisecond keys.
  cfg.*f.member=(value+f.unit/2)/f.unit*f.unit;
 }
 cfg.idle=std::min(cfg.idle,cfg.work-1);
 cfg.fullscreenIdleExempt=GetPrivateProfileIntW(L"EyeRest",L"IgnoreIdleInFullscreen",
  GetPrivateProfileIntW(L"EyeRest",L"IgnoreIdleForFullscreenVideo",
   GetPrivateProfileIntW(L"EyeRest",L"VideoIdleResetMinutes",defaults.fullscreenIdleExempt,ini.c_str())!=0,
   ini.c_str())!=0,ini.c_str())!=0;
 cfg.fullscreen=int(GetPrivateProfileIntW(L"EyeRest",L"AvoidFullscreen",defaults.fullscreen,ini.c_str()))>0;
 cfg.missedNotice=int(GetPrivateProfileIntW(L"EyeRest",L"MissedBreakNotice",defaults.missedNotice,ini.c_str()))>0;
 cfg.loginNotice=int(GetPrivateProfileIntW(L"EyeRest",L"LoginNotice",defaults.loginNotice,ini.c_str()))>0;
 cfg.autoCheckUpdates=GetPrivateProfileIntW(L"EyeRest",L"AutoInstallUpdates",defaults.autoCheckUpdates,ini.c_str())!=0;
 cfg.nextUpdateCheckDay=GetPrivateProfileIntW(L"EyeRest",L"NextUpdateCheckDay",0,ini.c_str());
 wchar_t locale[16]{};
 GetPrivateProfileStringW(L"EyeRest",L"Language",L"",locale,16,ini.c_str());
 cfg.language=languageForWindowsUI(GetUserDefaultUILanguage());
 if(locale[0])cfg.language=wcscmp(locale,languageKey(Language::SimplifiedChinese))==0?
  Language::SimplifiedChinese:Language::English;
}

bool commitProfile(const std::wstring& temp,const std::wstring& path,bool written) {
 WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp.c_str());
 if(written&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
  return true;
 DeleteFileW(temp.c_str());
 return false;
}

bool writeHistoryValue(const std::wstring& path) {
 auto write=[&](const wchar_t* key,const std::wstring& value) {
  return WritePrivateProfileStringW(L"History",key,value.c_str(),path.c_str())!=0;
 };
 std::wstring details;
 for(const BreakRecord& record:breakHistory) {
  details+=std::to_wstring(record.timestamp)+L","+std::to_wstring(record.duration)+L";";
 }
 return write(L"RecentBreaks",breakResults())&&write(L"RecentBreakDetails",details)&&
  (!missedBreaks||(write(L"MissedBreaks",std::to_wstring(missedBreaks))&&
   write(L"EyeUseSeconds",std::to_wstring(eyeUseMs/1000))));
}

void refreshHistoryWindow();

void saveHistory() {
 if(!historyDirty||historyPath.empty())return;
 std::wstring temp=historyPath+L".tmp";
 DeleteFileW(temp.c_str());
 historyDirty=!commitProfile(temp,historyPath,writeHistoryValue(temp));
 refreshHistoryWindow();
}

void resetEyeUse() {
 if(eyeUseMs&&missedBreaks)historyDirty=true;
 eyeUseStart=eyeUseMs=0;
 noticeEyeUseSeconds=0;
 saveHistory();
}

void readBreakDetails(const wchar_t* text) {
 auto restored=breakHistory;
 const wchar_t* start=text;
 for(BreakRecord& record:restored) {
  wchar_t* end=nullptr;
  if(*start<L'0'||*start>L'9')return;
  ULONGLONG timestamp=std::wcstoull(start,&end,10);
  if(*end!=L','||timestamp>ULONGLONG(LLONG_MAX))return;
  start=end+1;
  if(*start<L'0'||*start>L'9')return;
  ULONGLONG duration=std::wcstoull(start,&end,10);
  if(*end!=L';'||duration==ULLONG_MAX)return;
  record.timestamp=timestamp;
  record.duration=record.completed?duration:0;
  start=end+1;
 }
 if(!*start)breakHistory.swap(restored);
}

void readHistory() {
 bool missing=GetFileAttributesW(historyPath.c_str())==INVALID_FILE_ATTRIBUTES&&
  GetLastError()==ERROR_FILE_NOT_FOUND;
 const std::wstring& source=missing?ini:historyPath;
 wchar_t saved[breakHistoryLimit+2]{};
 DWORD length=GetPrivateProfileStringW(L"History",L"RecentBreaks",L"",saved,
  DWORD(sizeof(saved)/sizeof(saved[0])),source.c_str());
 breakHistory.clear();
 if(length<=breakHistoryLimit&&std::all_of(saved,saved+length,[](wchar_t c){return c==L'0'||c==L'1';})) {
  for(DWORD i=0;i<length;++i)breakHistory.push_back({saved[i]==L'1'});
  wchar_t details[42*breakHistoryLimit+2]{};
  if(GetPrivateProfileStringW(L"History",L"RecentBreakDetails",L"",details,
   DWORD(std::size(details)),source.c_str()))readBreakDetails(details);
 }
 const auto lastSuccess=std::find_if(breakHistory.rbegin(),breakHistory.rend(),breakCompleted);
 const auto recentMisses=unsigned(lastSuccess-breakHistory.rbegin());
 const auto oldMisses=GetPrivateProfileIntW(L"History",L"FullscreenMissedBreaks",0,source.c_str());
 missedBreaks=std::min(unsigned(INT_MAX),
  GetPrivateProfileIntW(L"History",L"MissedBreaks",int(std::min(unsigned(INT_MAX),std::max(oldMisses,recentMisses))),
   source.c_str()));
 eyeUseMs=missedBreaks?1000*ULONGLONG(std::min(unsigned(INT_MAX),
  GetPrivateProfileIntW(L"History",L"EyeUseSeconds",0,source.c_str()))):0;
 historyDirty=missing;
}

bool saveConfig(bool showError=true) {
 saveHistory();
 std::wstring temp=ini+L".tmp"; DeleteFileW(temp.c_str()); bool ok=true;
 auto put=[&](const wchar_t* k,int v) { wchar_t s[32]; swprintf(s,32,L"%d",v); if(!WritePrivateProfileStringW(L"EyeRest",k,s,temp.c_str()))ok=false; };
 for(const Field& f:fields)put(f.key,cfg.*f.member);
 put(L"AvoidFullscreen",cfg.fullscreen?1:0);
 put(L"MissedBreakNotice",cfg.missedNotice?1:0);
 put(L"LoginNotice",cfg.loginNotice?1:0);
 put(L"AutoInstallUpdates",cfg.autoCheckUpdates?1:0);
 put(L"NextUpdateCheckDay",int(cfg.nextUpdateCheckDay));
 put(L"IgnoreIdleInFullscreen",cfg.fullscreenIdleExempt?1:0);
 if(!WritePrivateProfileStringW(L"EyeRest",L"Language",languageKey(cfg.language),temp.c_str()))ok=false;
 // Keep the legacy copy if moving the history to its own file failed.
 if(historyDirty&&!breakHistory.empty()&&!writeHistoryValue(temp))ok=false;
 ok=commitProfile(temp,ini,ok);
 if(!ok&&showError&&!testMode)MessageBoxW(settings?settings:host,tr(Text::ConfigWriteFailed),appCaption(Text::SaveFailed).c_str(),MB_OK|MB_ICONWARNING);
 return ok;
}
void recordBreak(bool completed,ULONGLONG t=now()) {
 if(completed) {
  missedBreaks=0;
  eyeUseMs=0;
  if(eyeUseStart)eyeUseStart=t;
 } else {
  missedBreaks=std::min(unsigned(INT_MAX),missedBreaks+1);
  bool trackingEyeUse=eyeUseStart!=0;
  endEyeUse(t);
  noticeEyeUseSeconds=unsigned(eyeUseMs/1000);
  if(trackingEyeUse)beginEyeUse(t);
 }
 if(breakHistory.size()==breakHistoryLimit)breakHistory.erase(breakHistory.begin());
 breakHistory.push_back({completed,completed?restWallStart:wallTime(),
  completed&&t>=restStart?(t-restStart)/1000:0});
 historyDirty=true;
 saveHistory();
}

std::wstring startupShortcut() {
 if(testMode)return ini+L".startup-test.lnk";
 wchar_t folder[MAX_PATH]{};
 if(FAILED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,SHGFP_TYPE_CURRENT,folder)))return {};
 std::wstring dir=std::wstring(folder)+L"\\";
 std::wstring shortcut=dir+L"Screen Interlude.lnk", legacy=dir+L"EyeRest.lnk";
 if(GetFileAttributesW(shortcut.c_str())==INVALID_FILE_ATTRIBUTES&&
  GetFileAttributesW(legacy.c_str())!=INVALID_FILE_ATTRIBUTES)return legacy;
 return shortcut;
}

std::wstring readStartupTarget() {
 std::wstring shortcut=startupShortcut();
 if(shortcut.empty())return {};
 IShellLinkW* link=nullptr;
 if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,
  reinterpret_cast<void**>(&link))))return {};
 IPersistFile* file=nullptr;
 wchar_t target[32768]{};
 if(SUCCEEDED(link->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&file)))) {
  if(SUCCEEDED(file->Load(shortcut.c_str(),STGM_READ)))
   link->GetPath(target,32768,nullptr,SLGP_RAWPATH);
  file->Release();
 }
 link->Release();
 return target;
}

bool startupTargetsThisCopy(const std::wstring& target) {
 return !target.empty()&&CompareStringOrdinal(target.c_str(),-1,executablePath.c_str(),-1,TRUE)==CSTR_EQUAL;
}

bool writeStartupTarget(const std::wstring& target) {
 std::wstring shortcut=startupShortcut();
 if(shortcut.empty())return false;
 if(target.empty()) {
  if(DeleteFileW(shortcut.c_str()))return true;
  DWORD error=GetLastError();
  return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
 }
 IShellLinkW* link=nullptr;
 HRESULT result=CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,
  reinterpret_cast<void**>(&link));
 if(FAILED(result))return false;
 result=link->SetPath(target.c_str());
 if(SUCCEEDED(result))result=link->SetArguments(L"--autostart");
 if(SUCCEEDED(result))result=link->SetDescription(tr(Text::AppName));
 IPersistFile* file=nullptr;
 if(SUCCEEDED(result))result=link->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&file));
 if(SUCCEEDED(result)) {
  result=file->Save(shortcut.c_str(),TRUE);
  file->Release();
 }
 link->Release();
 return SUCCEEDED(result);
}

bool fullscreenWindow(HWND w,bool clientOnly=false) {
 if(!w||w==settings||w==testWindow||w==toast||isMask(w)||IsIconic(w))return false;
 wchar_t cls[128]{}; GetClassNameW(w,cls,128); if(wcscmp(cls,L"Progman")==0||wcscmp(cls,L"WorkerW")==0||wcscmp(cls,L"Shell_TrayWnd")==0)return false;
 RECT r{};
 if(clientOnly) {
  POINT origin{};
  if(!GetClientRect(w,&r)||!ClientToScreen(w,&origin))return false;
  OffsetRect(&r,origin.x,origin.y);
 } else if(!GetWindowRect(w,&r))return false;
 MONITORINFO mi{sizeof(mi)};
 if(!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))return false;
 return r.left<=mi.rcMonitor.left&&r.top<=mi.rcMonitor.top&&r.right>=mi.rcMonitor.right&&r.bottom>=mi.rcMonitor.bottom;
}
bool fullscreenActive() {return cfg.fullscreen&&fullscreenWindow(GetForegroundWindow());}
void destroyToast();
bool rawInput(bool on) {
 if(testMode)return true;
 DWORD flags=on?DWORD(RIDEV_INPUTSINK):DWORD(RIDEV_REMOVE);
 RAWINPUTDEVICE d[2]={{1,2,flags,on?host:nullptr},{1,6,flags,on?host:nullptr}};
 return RegisterRawInputDevices(d,2,sizeof(RAWINPUTDEVICE))!=FALSE;
}
void armInput() {
 if(armed)return;
 armed=true;
 GetCursorPos(&origin);
 inputDpi=96;
 for(const Overlay& mask:masks) {
  RECT r{};
  if(GetWindowRect(mask.background,&r)&&PtInRect(&r,origin)) {
   inputDpi=dpiOf(mask.background);
   break;
  }
 }
 for(int i=0;i<256;++i)down[i]=(GetAsyncKeyState(i)&0x8000)!=0;
 inputRegistered=rawInput(true);
}
bool maskMouseMoved() {
 POINT cursor{};
 return GetCursorPos(&cursor)&&passedMouseDistance(origin,cursor,maskOptions().mouse,inputDpi);
}
bool presentOverlayText(Overlay& overlay,double fraction,bool redraw=false,const RECT* dirty=nullptr) {
 BYTE opacity=alpha(fraction);
 if(!redraw&&overlay.shownText==opacity)return true;
 POINT destination=overlay.position, source{};
 SIZE dimensions=overlay.size;
 BLENDFUNCTION blend{AC_SRC_OVER,0,opacity,AC_SRC_ALPHA};
 if(dirty&&overlay.shownText==opacity) {
  UPDATELAYEREDWINDOWINFO info{sizeof(info)};
  info.pptDst=&destination;
  info.psize=&dimensions;
  info.hdcSrc=overlay.textDC;
  info.pptSrc=&source;
  info.pblend=&blend;
  info.dwFlags=ULW_ALPHA|ULW_EX_NORESIZE;
  info.prcDirty=dirty;
  if(UpdateLayeredWindowIndirect(overlay.text,&info)) {
#ifdef EYEREST_DIAGNOSTICS
   ++partialTextUpdates;
#endif
   return true;
  }
 }
 if(!UpdateLayeredWindow(overlay.text,nullptr,&destination,&dimensions,
  overlay.textDC,&source,0,&blend,ULW_ALPHA)) {
  overlay.shownText=-1;
  return false;
 }
 overlay.shownText=opacity;
 return true;
}

void showOverlayBackground(Overlay& overlay,double fraction,int percent) {
 BYTE opacity=backgroundAlpha(fraction,percent);
 if(overlay.shownBackground!=opacity&&
  SetLayeredWindowAttributes(overlay.background,0,opacity,LWA_ALPHA))
  overlay.shownBackground=opacity;
}

void setMaskVisibility(double fraction) {
 maskVisibility=fraction;
 for(Overlay& mask:masks) {
  showOverlayBackground(mask,fraction,maskOptions().opacity);
  presentOverlayText(mask,maskVisibility);
 }
}

RECT maskPanel(UINT dpi,const RECT& client) {
 int width=std::min(int(client.right),MulDiv(480,dpi,96));
 int left=(client.right-width)/2;
 int mid=client.bottom/2;
 return RECT{left,std::max(0,mid-MulDiv(isMaskTest()?178:146,dpi,96)),left+width,
  std::min(int(client.bottom),mid+MulDiv(180,dpi,96))};
}

bool resizeOverlayText(Overlay& mask,int width,int height) {
 if(mask.textBitmap&&mask.size.cx==width&&mask.size.cy==height)return true;
 if(!mask.textDC)mask.textDC=CreateCompatibleDC(nullptr);
 if(!mask.textDC)return false;
 BITMAPINFO info{};
 info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 info.bmiHeader.biWidth=width;
 info.bmiHeader.biHeight=-height;
 info.bmiHeader.biPlanes=1;
 info.bmiHeader.biBitCount=32;
 info.bmiHeader.biCompression=BI_RGB;
 void* bits=nullptr;
 HBITMAP bitmap=CreateDIBSection(mask.textDC,&info,DIB_RGB_COLORS,&bits,nullptr,0);
 if(!bitmap)return false;
 HGDIOBJ previous=SelectObject(mask.textDC,bitmap);
 if(!previous||previous==HGDI_ERROR) {
  DeleteObject(bitmap);
  return false;
 }
 if(mask.textBitmap)DeleteObject(mask.textBitmap);
 mask.textBitmap=bitmap;
 mask.pixels=static_cast<DWORD*>(bits);
 mask.size=SIZE{width,height};
 return true;
}

bool drawMaskText(Overlay& mask,bool clockOnly=false) {
 HWND background=mask.background;
 clockOnly=clockOnly&&mask.textBitmap&&mask.textDpi;
 if(!clockOnly) {
  RECT client{};
  POINT corner{};
  if(!GetClientRect(background,&client)||!ClientToScreen(background,&corner))return false;
  UINT dpi=dpiOf(background);
  RECT panel=maskPanel(dpi,client);
  int width=panel.right-panel.left, height=panel.bottom-panel.top;
  if(width<=0||height<=0||!resizeOverlayText(mask,width,height))return false;
  mask.position={corner.x+panel.left,corner.y+panel.top};
  mask.clockCenter=client.bottom/2-panel.top;
  mask.clockRect={0,mask.clockCenter+MulDiv(-51,dpi,96),width,mask.clockCenter+MulDiv(37,dpi,96)};
  if(dpi!=mask.textDpi&&mask.clockFont) {
   DeleteObject(mask.clockFont);
   mask.clockFont=nullptr;
  }
  mask.textDpi=dpi;
 }
 if(!mask.clockFont)mask.clockFont=fontAtDpi(mask.textDpi,50,FW_SEMIBOLD,ANTIALIASED_QUALITY);
 int width=mask.size.cx, height=mask.size.cy, top=mask.clockCenter;
 auto px=[&](int n){return MulDiv(n,mask.textDpi,96);};
 HDC dc=mask.textDC;
 DWORD* pixels=mask.pixels;
 int timerStart=std::clamp(int(mask.clockRect.top),0,height);
 int timerEnd=std::clamp(int(mask.clockRect.bottom),timerStart,height);
 int firstRow=clockOnly?timerStart:0, lastRow=clockOnly?timerEnd:height;
 std::fill_n(pixels+size_t(firstRow)*width,size_t(lastRow-firstRow)*width,0);

 auto line=[&](int y1,int y2) {
  return RECT{0,top+px(y1),width,top+px(y2)};
 };
 constexpr UINT centered=DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX;
 auto text=[&](int y1,int y2,const wchar_t* value,int size,int weight=FW_NORMAL) {
  textLine(background,dc,line(y1,y2),value,size,maskTextColor,weight,centered,ANTIALIASED_QUALITY);
 };
 wchar_t clock[64];
 formatRestClock(clock,restClockSecond,maskOptions().rest);
 drawTextLine(dc,mask.clockRect,clock,mask.clockFont,maskTextColor,centered);
 if(!clockOnly) {
  Language language=maskOptions().language;
  if(isMaskTest())text(-175,-146,tr(Text::TestCaption,language),14,FW_SEMIBOLD);
  text(-142,-88,breakPrompt(language),34,FW_BOLD);
  text(-87,-58,tr(Text::RestYourEyes,language),16);
  text(71,99,healthText(language).c_str(),16);
  const wchar_t* hint=tr(phase==Phase::FadeOut?Text::Returning:
   armed?(inputRegistered?Text::InputExit:Text::EscapeExit):Text::Entering,language);
  text(138,169,hint,13);
 }

 GdiFlush();
 // Convert the white glyph mask to premultiplied pixels, tinting only the timer row.
 for(int y=firstRow;y<lastRow;++y) {
  bool greenTimer=succeeded&&y>=timerStart&&y<timerEnd;
  DWORD* row=pixels+size_t(y)*width;
  for(int x=0;x<width;++x) {
   DWORD value=row[x];
   DWORD coverage=value&0xff;
   row[x]=greenTimer?(coverage<<24)|((coverage*111/255)<<16)|
    ((coverage*225/255)<<8)|(coverage*162/255):coverage*0x01010101u;
  }
 }
 if(clockOnly) {
  RECT dirty{0,timerStart,width,timerEnd};
  const RECT* region=phase==Phase::Rest&&!IsRectEmpty(&dirty)?&dirty:nullptr;
  return presentOverlayText(mask,maskVisibility,true,region);
 }
 int barWidth=std::min(px(360),width*4/5), barLeft=(width-barWidth)/2;
 int barTop=std::clamp(top+px(106),0,height);
 int barBottom=std::clamp(top+px(122),barTop,height);
 int border=std::max(1,px(1));
 int innerWidth=std::max(0,barWidth-2*border);
 int percentage=healthPercent(completedBreaks(),breakHistory.size());
 int filled=MulDiv(innerWidth,percentage,100);
 COLORREF color=healthColor(percentage);
 DWORD fillPixel=0xff000000u|(DWORD(GetRValue(color))<<16)|
  (DWORD(GetGValue(color))<<8)|GetBValue(color);
 constexpr DWORD framePixel=0xffa6aeab, trackPixel=0xff202524;
 for(int y=barTop;y<barBottom;++y) {
  DWORD* row=pixels+size_t(y)*width+barLeft;
  std::fill_n(row,barWidth,framePixel);
  if(innerWidth&&y>=barTop+border&&y<barBottom-border) {
   std::fill_n(row+border,innerWidth,trackPixel);
   std::fill_n(row+border,filled,fillPixel);
  }
 }

 return presentOverlayText(mask,maskVisibility,true);
}

void repaintText(bool clockOnly=false) {
 for(Overlay& mask:masks)drawMaskText(mask,clockOnly);
}

constexpr DWORD overlayStyle=WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED;

HWND createOverlayText(HWND owner,POINT position) {
 return CreateWindowExW(overlayStyle|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,L"EyeRest.OverlayText",
  nullptr,WS_POPUP,position.x,position.y,1,1,owner,nullptr,instance,nullptr);
}

void destroyOverlay(Overlay& overlay) {
 // Destroying the owner also destroys its text window.
 if(overlay.background)DestroyWindow(overlay.background);
 if(overlay.textDC)DeleteDC(overlay.textDC);
 if(overlay.textBitmap)DeleteObject(overlay.textBitmap);
 if(overlay.clockFont)DeleteObject(overlay.clockFont);
 overlay={};
}

void destroyToast() {
 if(toast)requestInstallRetry();
 toastFrameAt=0;
 armAnimationTimer();
 destroyOverlay(toastOverlay);
 noticeKind=NoticeKind::Regular;
}

void markSuccessAt(ULONGLONG t) {
 if(!succeeded&&t-restStart>=ULONGLONG(maskOptions().rest)*1000) {
  succeeded=true;
  if(!isMaskTest())recordBreak(true,t);
 }
}

void finalizeRestDuration(ULONGLONG t) {
 if(!succeeded||isMaskTest()||breakHistory.empty()||t<restStart)return;
 BreakRecord& record=breakHistory.back();
 if(!record.completed||record.timestamp!=restWallStart)return;
 const auto duration=(t-restStart)/1000;
 if(duration<=record.duration)return;
 record.duration=duration;
 historyDirty=true;
 saveHistory();
}

void updateRestClock(ULONGLONG t) {
 ULONGLONG elapsed=t-restStart;
 ULONGLONG second=elapsed/1000;
 bool redraw=second!=restClockSecond, inputUnlocked=false;
 restClockSecond=second;
 if(!armed&&phase==Phase::Rest) {
  armInput();
  inputUnlocked=true;
 }
 bool alreadySucceeded=succeeded;
 markSuccessAt(t);
 bool reachedTarget=succeeded!=alreadySucceeded;
 if(redraw||inputUnlocked||reachedTarget)
  repaintText(!inputUnlocked&&(!reachedTarget||isMaskTest()));
 // Schedule against the next second of this rest, even when a timer fires late.
 ULONGLONG current=now();
 UINT delay=restTickDelay(current-restStart,restClockSecond);
 SetTimer(host,HEARTBEAT,delay,nullptr);
}

void clearMasks() {
 if(inputRegistered)rawInput(false);
 inputRegistered=armed=false;
 for(Overlay& mask:masks)destroyOverlay(mask);
 masks.clear();
}

void showMissedBreakNotice();
void finishFlowMask(bool missed);
void cancelTestFlow();

void finishRest() {
 if(phase!=Phase::FadeOut)finalizeRestDuration(now());
 bool missed=phase==Phase::FadeOut&&restKind==RestKind::Scheduled&&!succeeded;
 bool flowMissed=phase==Phase::FadeOut&&isMaskTest()&&!succeeded;
 HWND foreground=GetForegroundWindow();
 bool restore=isMask(foreground)||foreground==host;
 clearMasks();
 maskFrameAt=0;
 armAnimationTimer();
 bool incompleteManual=restKind==RestKind::Manual&&!succeeded;
 if(incompleteManual) {
  scheduledRestAt=restAtBeforeManual;
  preserveRestDeadline=true;
 }
 if(isMaskTest()||incompleteManual)phase=phaseBeforeRest;
 else {
  phase=Phase::Work;
  resetWork();
 }
 lastActivityAt=now();
 beginEyeUse(lastActivityAt);
 refreshWorkTimer();
 restKind=RestKind::Scheduled;
 if(restore&&previous&&IsWindow(previous))SetForegroundWindow(previous);
 previous=nullptr;
 if(missed)showMissedBreakNotice();
 if(testFlow==TestFlow::ActiveMask)finishFlowMask(flowMissed);
}

void beginExit(ULONGLONG t) {
 if(phase!=Phase::Rest)return;
 restClockSecond=(t-restStart)/1000;
 markSuccessAt(t);
 finalizeRestDuration(t);
 if(host&&!isMaskTest())KillTimer(host,HEARTBEAT);
 if(restKind==RestKind::Scheduled&&!succeeded)recordBreak(false,t);
 exitVisibility=maskVisibility;
 phase=Phase::FadeOut;
 animationStart=t;
 if(inputRegistered)rawInput(false);
 inputRegistered=armed=false;
 int fadeOut=maskOptions().fadeOut;
 if(fadeOut==0)finishRest();
 else {
  repaintText();
  scheduleFrame(maskFrameAt,animationStart,{fadeOut,maskOptions().opacity,exitVisibility,false},exitVisibility);
 }
}
constexpr wchar_t nonFullscreenProperty[]=L"NonRudeHWND";

LRESULT CALLBACK MaskProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_ERASEBKGND:return 1;
 case WM_NCHITTEST:return HTTRANSPARENT;
 case WM_DPICHANGED: {
  const auto* r=reinterpret_cast<const RECT*>(lp);
  SetWindowPos(w,HWND_TOPMOST,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE);
  repaintText();
  return 0;
 }
 case WM_PAINT: {
  PAINTSTRUCT ps;
  HDC dc=BeginPaint(w,&ps);
  FillRect(dc,&ps.rcPaint,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
  EndPaint(w,&ps);
  return 0;
 }
 case WM_KEYDOWN:
  if(wp==VK_ESCAPE&&armed&&!inputRegistered&&(lp&(1L<<30))==0)beginExit(now());
  return 0;
 case WM_CLOSE:return 0;
 case WM_NCDESTROY:
  RemovePropW(w,nonFullscreenProperty);
  break;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
BOOL CALLBACK createMask(HMONITOR, HDC, LPRECT r, LPARAM) {
 Overlay mask;
 mask.background=CreateWindowExW(overlayStyle|WS_EX_TRANSPARENT,L"EyeRest.Mask",appCaption(Text::Break,maskOptions().language).c_str(),
  WS_POPUP,r->left,r->top,r->right-r->left,r->bottom-r->top,nullptr,nullptr,instance,nullptr);
 if(!mask.background)return TRUE;
 // Tell the Windows shell this screen-sized window is an overlay before showing it.
 SetPropW(mask.background,nonFullscreenProperty,reinterpret_cast<HANDLE>(TRUE));
 mask.text=createOverlayText(mask.background,POINT{r->left,r->top});
 if(!mask.text||!drawMaskText(mask)) {
  destroyOverlay(mask);
  return TRUE;
 }
 showOverlayBackground(mask,maskVisibility,maskOptions().opacity);
 masks.push_back(mask);
 if(!testMode) {
  ShowWindow(mask.background,SW_SHOWNOACTIVATE);
  ShowWindow(mask.text,SW_SHOWNOACTIVATE);
 }
 return TRUE;
}
void focusMaskAtCursor() {
 if(testMode||masks.empty())return;
 HWND active=masks.front().background;
 POINT cursor{};
 GetCursorPos(&cursor);
 for(const Overlay& mask:masks) {
  RECT r{};
  if(GetWindowRect(mask.background,&r)&&PtInRect(&r,cursor)){active=mask.background;break;}
 }
 SetForegroundWindow(active);
 SetFocus(active);
}

void raiseToast() {
 if(!toast)return;
 constexpr UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
 SetWindowPos(toast,HWND_TOPMOST,0,0,0,0,flags);
 if(toastOverlay.text)SetWindowPos(toastOverlay.text,HWND_TOPMOST,0,0,0,0,flags);
}

void startRest(RestKind kind=RestKind::Scheduled,const Config& options=cfg) {
 if(testFlow==TestFlow::IdleActive)cancelTestFlow();
 if(idleLatched)resetWork();
 setActivityInput(false);
 phaseBeforeRest=phase;
 if(kind==RestKind::Manual)restAtBeforeManual=nextRestAt();
 restKind=kind;
 stopFullscreenWatch();
 advancePrompt();
 if(isMaskTest())maskTestConfig=options;
 previous=GetForegroundWindow();
 succeeded=false;
 restStart=animationStart=now();
 restWallStart=wallTime();
 endEyeUse(restStart);
 restClockSecond=0;
 phase=Phase::FadeIn;
 int fadeIn=maskOptions().fadeIn;
 maskVisibility=fadeIn==0?1.0:0.0;
 EnumDisplayMonitors(nullptr,nullptr,createMask,0);
 if(masks.empty()) {
  finishRest();
  return;
 }
 // Keep exit keystrokes out of the app beneath the mask.
 focusMaskAtCursor();
 raiseToast();
 if(fadeIn==0)phase=Phase::Rest;
 else scheduleFrame(maskFrameAt,animationStart,{fadeIn,maskOptions().opacity},maskVisibility);
 updateRestClock(now());
}
void dismissToast(HWND w) {
 ULONGLONG t=now();
 if(!w||w!=toast||(noticeKind==NoticeKind::Idle&&idleLatched)||
  noticeKind==NoticeKind::IdleTest||
  (toastFadeOutAt&&t>=toastFadeOutAt))return;
 int fadeOut=toastOptions().toastOut;
 if(fadeOut==0) {
  destroyToast();
  return;
 }
 toastExitVisibility=toastVisibility;
 toastFadeOutAt=t;
 scheduleFrame(toastFrameAt,toastFadeOutAt,{fadeOut,toastOptions().opacity,toastExitVisibility,false},toastVisibility);
}

LRESULT CALLBACK ToastProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
 case WM_LBUTTONUP:dismissToast(w);return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PAINT: {
  PAINTSTRUCT ps;
  HDC dc=BeginPaint(w,&ps);
  FillRect(dc,&ps.rcPaint,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
  EndPaint(w,&ps);
  return 0;
 }
 }
 return DefWindowProcW(w,msg,wp,lp);
}

std::wstring missedNoticeText(Language language,unsigned seconds) {
 wchar_t detail[128]{};
 swprintf(detail,128,tr(Text::MissedDetail,language),seconds/60);
 return detail;
}

std::wstring toastTitle(const Config& options) {
 if(noticeKind==NoticeKind::Started)return tr(Text::StartedTitle,options.language);
 if(noticeKind==NoticeKind::Idle)return tr(Text::IdleTitle,options.language);
 if(noticeKind==NoticeKind::IdleTest)return tr(Text::IdleTestTitle,options.language);
 if(noticeKind==NoticeKind::RestartedTest)return tr(Text::RestartedTestTitle,options.language);
 if(isDeferredNotice()) {
  wchar_t title[96]{};
  swprintf(title,96,tr(isNoticeTest()?Text::DeferredTestTitle:Text::DeferredTitle,options.language),
   options.maxDelay);
  return title;
 }
 if(isMissedNotice()) {
  if(isNoticeTest())return tr(Text::MissedTestTitle,options.language);
  if(toastMissedCount==1)return tr(Text::MissedTitle,options.language);
  wchar_t title[96]{};
  swprintf(title,std::size(title),tr(Text::MissedPluralTitle,options.language),toastMissedCount);
  return title;
 }
 return tr(isNoticeTest()?Text::NoticeTestTitle:Text::NoticeTitle,options.language);
}

bool drawToastText() {
 RECT bounds{};
 if(!toast||!GetWindowRect(toast,&bounds))return false;
 int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
 if(width<=0||height<=0||!resizeOverlayText(toastOverlay,width,height))return false;
 toastOverlay.position=POINT{bounds.left,bounds.top};
 DWORD* pixels=toastOverlay.pixels;
 size_t pixelCount=size_t(width)*height;
 std::fill_n(pixels,pixelCount,0);
 HDC dc=toastOverlay.textDC;
 RECT line{scale(toast,20),scale(toast,14),width-scale(toast,20),scale(toast,46)};
 constexpr UINT align=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS;
 const Config& options=toastOptions();
 Language language=options.language;
 textLine(toast,dc,line,toastTitle(options).c_str(),17,maskTextColor,FW_BOLD,align,ANTIALIASED_QUALITY);
 line.top=scale(toast,48);
 line.bottom=scale(toast,84);
 std::wstring detail;
 if(noticeKind==NoticeKind::Started)detail=tr(Text::StartedDetail,language);
 else if(isIdleNotice(noticeKind))detail=tr(Text::InputExit,language);
 else if(noticeKind==NoticeKind::RestartedTest)detail=tr(Text::RestartedTestDetail,language);
 else if(isMissedNotice())detail=missedNoticeText(language,toastEyeUseSeconds);
 else if(isDeferredNotice())detail=tr(Text::DeferredUntilExit,language);
 else if(isNoticeTest()&&!options.preview)detail=tr(Text::NoticeDisabled,language);
 else detail=previewCountdown(toastLeadMs,language);
 textLine(toast,dc,line,detail.c_str(),14,maskTextColor,FW_NORMAL,align,ANTIALIASED_QUALITY);
 GdiFlush();
 for(size_t i=0;i<pixelCount;++i)pixels[i]=(pixels[i]&0xff)*0x01010101u;
 return presentOverlayText(toastOverlay,toastVisibility,true);
}

void setToastVisibility(double fraction) {
 toastVisibility=fraction;
 showOverlayBackground(toastOverlay,fraction,toastOptions().opacity);
 presentOverlayText(toastOverlay,fraction);
}

POINT positionToast(const RECT& area) {
 int margin=scale(toast,20);
 int width=std::min(scale(toast,360),int(area.right-area.left));
 int height=std::min(scale(toast,100),int(area.bottom-area.top));
 POINT position{std::max(area.left,area.right-width-margin),std::max(area.top,area.bottom-height-margin)};
 SetWindowPos(toast,HWND_TOPMOST,position.x,position.y,width,height,SWP_NOACTIVATE);
 return position;
}

void showToast(NoticeKind kind,const Config& options=cfg,ULONGLONG previewOverride=0) {
 if(sessionUnavailable()||sessionAwayTick||(idleLatched&&kind!=NoticeKind::Idle))return;
 POINT cursor{};
 GetCursorPos(&cursor);
 MONITORINFO monitor{sizeof(monitor)};
 HMONITOR target=(kind==NoticeKind::Deferred||kind==NoticeKind::Missed)?
  MonitorFromWindow(GetForegroundWindow(),MONITOR_DEFAULTTONEAREST):
  MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);
 if(kind==NoticeKind::Started)
  target=MonitorFromWindow(FindWindowW(L"Shell_TrayWnd",nullptr),MONITOR_DEFAULTTOPRIMARY);
 if(!target)target=MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);
 if(!GetMonitorInfoW(target,&monitor))return;

 destroyToast();
 noticeKind=kind;
 if(isNoticeTest())noticeTestConfig=options;
 const Config& view=toastOptions();
 const RECT& area=monitor.rcWork;
 DWORD style=overlayStyle|WS_EX_NOACTIVATE;
 if(isIdleNotice(kind))style|=WS_EX_TRANSPARENT;
 toast=CreateWindowExW(style,
  L"EyeRest.Toast",appCaption(Text::Notice,view.language).c_str(),WS_POPUP,area.left,area.top,360,100,
  nullptr,nullptr,instance,nullptr);
 if(!toast){noticeKind=NoticeKind::Regular;return;}
 toastStart=now();
 if(kind==NoticeKind::Regular||kind==NoticeKind::Test) {
  ULONGLONG deadline=nextRestAt();
  toastLeadMs=kind==NoticeKind::Test?(previewOverride?previewOverride:previewLeadMs(view)):
   (deadline>toastStart?deadline-toastStart:0);
 }
 if(isMissedNotice()) {
  toastMissedCount=kind==NoticeKind::MissedTest?1:missedBreaks;
  toastEyeUseSeconds=kind==NoticeKind::MissedTest?unsigned(view.work)*60:noticeEyeUseSeconds;
 }
 toastFadeOutAt=isIdleNotice(kind)?0:toastStart+view.toastIn+ULONGLONG(view.toastHold)*1000;
 toastVisibility=view.toastIn==0?1.0:0.0;
 toastExitVisibility=1.0;
 POINT position=positionToast(area);
 toastOverlay.text=createOverlayText(toast,position);
 if(!toastOverlay.text||!drawToastText()) {
  destroyToast();
  return;
 }
 showOverlayBackground(toastOverlay,toastVisibility,view.opacity);
 if(!testMode) {
  ShowWindow(toast,SW_SHOWNOACTIVATE);
  ShowWindow(toastOverlay.text,SW_SHOWNOACTIVATE);
  raiseToast();
 }
 if(view.toastIn) scheduleFrame(toastFrameAt,toastStart,{view.toastIn,view.opacity},toastVisibility);
 else {
  toastFrameAt=toastFadeOutAt;
  armAnimationTimer();
 }
}

void cancelTestFlow() {
 if(testFlow==TestFlow::None)return;
 if(testFlow==TestFlow::IdleActive) {
  if(pauseStarted||sessionUnavailable())setActivityInput(false);
  if(noticeKind==NoticeKind::IdleTest)destroyToast();
 }
 testFlow=TestFlow::None;
 if(host)KillTimer(host,TEST_FLOW);
}

void finishIdleTest() {
 cancelTestFlow();
 showToast(NoticeKind::RestartedTest,flowConfig);
}

void finishFlowMask(bool missed) {
 cancelTestFlow();
 if(missed)showToast(NoticeKind::MissedTest,flowConfig);
}

void advanceTestFlow() {
 if(host)KillTimer(host,TEST_FLOW);
 if(!testWindow||!settings||sessionUnavailable()||sessionAwayTick) {
  cancelTestFlow();
  return;
 }
 switch(testFlow) {
 case TestFlow::IdleActive: {
  if(activityInputRegistered)return;
  pollActivity();
  if(testFlow==TestFlow::IdleActive)SetTimer(host,TEST_FLOW,activityPollMs,nullptr);
  return;
 }
 case TestFlow::FullscreenTimeout:
  cancelTestFlow();
  showToast(NoticeKind::MissedTest,flowConfig);
  return;
 case TestFlow::Preview:
  if(flowConfig.preview>0) {
   ULONGLONG lead=std::min<ULONGLONG>(flowConfig.preview*1000,3000);
   showToast(NoticeKind::Test,flowConfig,lead);
   testFlow=TestFlow::Mask;
   SetTimer(host,TEST_FLOW,UINT(lead)+flowConfig.toastIn,nullptr);
   return;
  }
  [[fallthrough]];
 case TestFlow::FullscreenResume:
 case TestFlow::Mask: {
  if(phase!=Phase::Work&&phase!=Phase::Preview) {
   cancelTestFlow();
   return;
  }
  if(testFlow==TestFlow::FullscreenResume&&noticeKind==NoticeKind::DeferredTest)destroyToast();
  testFlow=TestFlow::ActiveMask;
  startRest(RestKind::Test,flowConfig);
  return;
 }
 default:return;
 }
}

void startTestFlow(TestFlow scenario,const Config& options) {
 cancelTestFlow();
 flowConfig=options;
 testFlow=scenario;
 if(scenario==TestFlow::Preview) {
  flowConfig.rest=2*flowConfig.fadeIn/1000;
  advanceTestFlow();
 } else if(scenario==TestFlow::IdleActive) {
  testPointer.reset();
  showToast(NoticeKind::IdleTest,flowConfig);
  if(noticeKind!=NoticeKind::IdleTest) {
   cancelTestFlow();
   return;
  }
  setActivityInput(true);
  if(!activityInputRegistered)SetTimer(host,TEST_FLOW,activityPollMs,nullptr);
 } else {
  flowConfig.rest=std::max(std::min(options.rest,10),(options.fadeIn+999)/1000+3);
  showToast(NoticeKind::DeferredTest,flowConfig);
  SetTimer(host,TEST_FLOW,flowConfig.toastIn+2500,nullptr);
 }
}

void showMissedBreakNotice() {
 if(cfg.missedNotice&&!pauseStarted)showToast(NoticeKind::Missed);
}

void showPreview(ULONGLONG t=now()) {
 ULONGLONG deadline=nextRestAt();
 previewRestAt=deadline>t?deadline:t+previewLeadMs();
 phase=Phase::Preview;
 showToast(NoticeKind::Regular);
}

void animateToast(ULONGLONG t) {
 if(!toast)return;
 const Config& options=toastOptions();
 ULONGLONG age=t>=toastStart?t-toastStart:0;
 if(toastFadeOutAt&&t>=toastFadeOutAt) {
  Fade fade{options.toastOut,options.opacity,toastExitVisibility,false};
  ULONGLONG elapsed=t-toastFadeOutAt;
  if(elapsed>=ULONGLONG(fade.duration))destroyToast();
  else {
   setToastVisibility(fade.fraction(elapsed));
   scheduleFrame(toastFrameAt,toastFadeOutAt,fade,toastVisibility);
  }
 } else if(age<ULONGLONG(options.toastIn)) {
  Fade fade{options.toastIn,options.opacity};
  setToastVisibility(fade.fraction(age));
  scheduleFrame(toastFrameAt,toastStart,fade,toastVisibility);
 } else {
  setToastVisibility(1.0);
  toastFrameAt=toastFadeOutAt;
  armAnimationTimer();
 }
}

void animateMask(ULONGLONG t) { switch(phase) {
 case Phase::FadeIn: {
  Fade fade{maskOptions().fadeIn,maskOptions().opacity};
  ULONGLONG elapsed=t-animationStart;
  setMaskVisibility(fade.fraction(elapsed));
  if(elapsed>=ULONGLONG(fade.duration)) {
   phase=Phase::Rest;
   updateRestClock(t);
   maskFrameAt=0;
   armAnimationTimer();
  } else scheduleFrame(maskFrameAt,animationStart,fade,maskVisibility);
  break;
 }
 case Phase::FadeOut: {
  Fade fade{maskOptions().fadeOut,maskOptions().opacity,exitVisibility,false};
  ULONGLONG elapsed=t-animationStart;
  if(elapsed>=ULONGLONG(fade.duration))finishRest();
  else {
   setMaskVisibility(fade.fraction(elapsed));
   scheduleFrame(maskFrameAt,animationStart,fade,maskVisibility);
  }
  break;
 }
 default:break;
 }
}

void dispatchAnimations(bool windowTimer=false) {
 if(windowTimer)KillTimer(host,ANIMATE);
 armedFrameAt=0;
 dispatchingAnimations=true;
 ULONGLONG t=now();
 if(maskFrameAt&&maskFrameAt<=t) {
  maskFrameAt=0;
  animateMask(t);
 }
 if(toastFrameAt&&toastFrameAt<=t) {
  toastFrameAt=0;
  animateToast(t);
 }
 dispatchingAnimations=false;
 armAnimationTimer();
}

#ifdef EYEREST_DIAGNOSTICS
void animate(ULONGLONG t=now()) {
 animateMask(t);
 animateToast(t);
}
#endif

void trayIcon(HWND w,DWORD operation,const wchar_t* tip=nullptr,bool updateIcon=false) {
 NOTIFYICONDATAW n{sizeof(n)};
 n.hWnd=w;
 n.uID=1;
 if(operation!=NIM_DELETE) {
  n.uFlags=NIF_TIP;
  wcsncpy(n.szTip,tip?tip:tr(Text::AppName),127);
 }
 if(operation==NIM_ADD) {
  n.uFlags|=NIF_MESSAGE;
  n.uCallbackMessage=TRAY;
 }
 if(operation==NIM_ADD||updateIcon) {
  n.uFlags|=NIF_ICON;
  n.hIcon=appIcon();
 }
 Shell_NotifyIconW(operation,&n);
}
std::wstring lastTrayTip, trayStatus;
Text lastStatusText{};
ULONGLONG lastStatusDeadline=0;
Language lastStatusLanguage{};
bool statusCached=false;

void trayTip(bool refresh=false,bool updateIcon=false) {
 Text status=Text::BreakSoon;
 ULONGLONG deadline=0;
 if(locked||suspended||pauseStarted)status=Text::Paused;
 else if(sessionAwayTick||displayOff)status=Text::WaitingActivity;
 else if(phase!=Phase::Work&&phase!=Phase::Preview)status=isMaskTest()?Text::TestingOverlay:Text::OnBreak;
 else if(idleLatched)status=Text::WaitingActivity;
 else if(fullscreenDeferredAt)status=Text::PausedForFullscreen;
 else {
  deadline=nextRestAt();
  if(deadline<=now())status=phase==Phase::Preview?Text::BreakSoon:Text::WaitingBreak;
  else status=Text::Estimated;
 }
 if(!refresh&&statusCached&&status==lastStatusText&&deadline==lastStatusDeadline&&
  lastStatusLanguage==cfg.language)return;
 statusCached=true;
 lastStatusText=status;
 lastStatusDeadline=deadline;
 lastStatusLanguage=cfg.language;
 trayStatus=tr(status==Text::Estimated?Text::RunningTip:status);
 if(status==Text::Estimated) {
  ULONGLONG t=now();
  FILETIME time{};
  GetSystemTimeAsFileTime(&time);
  ULARGE_INTEGER ticks{};
  ticks.LowPart=time.dwLowDateTime;
  ticks.HighPart=time.dwHighDateTime;
  if(deadline>t)ticks.QuadPart+=(deadline-t)*10000;
  time={ticks.LowPart,ticks.HighPart};
  SYSTEMTIME utc{}, local{};
  if(FileTimeToSystemTime(&time,&utc)&&SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local)) {
   wchar_t label[64]{};
   swprintf(label,64,tr(status),unsigned(local.wHour),unsigned(local.wMinute));
   trayStatus=label;
  }
 }
 std::wstring tip=std::wstring(tr(Text::AppName))+L"\n"+trayStatus;
 if(tip!=lastTrayTip||updateIcon) {
  lastTrayTip=tip;
  trayIcon(host,NIM_MODIFY,tip.c_str(),updateIcon);
 }
}

bool isWorking() {return phase==Phase::Work||phase==Phase::Preview;}

void cancelPreview() {
 if(phase==Phase::Preview)phase=Phase::Work;
 if(toast&&(noticeKind==NoticeKind::Regular||noticeKind==NoticeKind::Deferred))destroyToast();
}

enum class ReminderAction { Wait, Notify, Rest };

ReminderAction reminderAction(ULONGLONG t,Phase workPhase=phase) {
 if(workPhase!=Phase::Work&&workPhase!=Phase::Preview)return ReminderAction::Wait;
 ULONGLONG deadline=nextRestAt();
 if(workPhase==Phase::Preview||preserveRestDeadline) {
  if(t>=deadline)return ReminderAction::Rest;
 }
 if(workPhase!=Phase::Work)return ReminderAction::Wait;
 if(t>=deadline||deadline-t<=previewLeadMs())
  return cfg.preview>0?ReminderAction::Notify:ReminderAction::Rest;
 return ReminderAction::Wait;
}

ULONGLONG fullscreenLimitAt() {
 return fullscreenDeferredAt+ULONGLONG(cfg.maxDelay)*60000;
}

bool handleFullscreenReminder(ULONGLONG t,bool fullscreen) {
 if(fullscreenDeferredAt&&cfg.fullscreen&&t>=fullscreenLimitAt()) {
  cancelTestFlow();
  recordBreak(false,t);
  phase=Phase::Work;
  resetWork(t);
  showMissedBreakNotice();
  return true;
 }
 if(fullscreen) {
  if(!fullscreenDeferredAt) {
   fullscreenWaiting=t<nextRestAt();
   if(fullscreenWaiting) {
    // A temporary fullscreen window can hide the toast without rearming the preview.
    if(toast&&noticeKind==NoticeKind::Regular)destroyToast();
    return true;
   }
   cancelPreview();
   fullscreenDeferredAt=t;
   cancelTestFlow();
   showToast(NoticeKind::Deferred);
  }
  return true;
 }
 fullscreenWaiting=false;
 if(!fullscreenDeferredAt)return false;
 fullscreenDeferredAt=0;
 previewRestAt=0;
 cancelTestFlow();
 if(noticeKind==NoticeKind::Deferred)destroyToast();
 startRest();
 return true;
}

ULONGLONG idleLimitMs() {return ULONGLONG(cfg.idle)*60000;}

ULONGLONG workIdleLimit(ULONGLONG t,ULONGLONG& idle,HWND foreground) {
 ULONGLONG limit=idleLimitMs();
 bool wasExempt=fullscreenIdleActive;
 fullscreenIdleActive=!idleLatched&&cfg.fullscreenIdleExempt&&(wasExempt||idle>=limit)&&fullscreenWindow(foreground,true);
 if(fullscreenIdleActive)return ULLONG_MAX;
 // Start a fresh inactivity window without moving the scheduled break.
 if(wasExempt&&!idleLatched) {
  lastActivityAt=t;
  idle=0;
 }
 return limit;
}

void scheduleRest(ULONGLONG t,ULONGLONG idle,ULONGLONG limit=0) {
 if(!limit)limit=idleLimitMs();
 if(idle>=limit) {
  if(!idleLatched) {
   resetEyeUse();
   resetWork(t);
   cancelPreview();
   cancelTestFlow();
   idleLatched=true;
   setActivityInput(true);
  }
  if(!toast||noticeKind!=NoticeKind::Idle)showToast(NoticeKind::Idle);
  return;
 }
 ULONGLONG activity=idleLatched&&idle<t?t-idle:t;
 if(idleLatched)resetWork(activity);
 beginEyeUse(activity);
 if(fullscreenDeferredAt&&handleFullscreenReminder(t,fullscreenActive()))return;
 ReminderAction action=reminderAction(t);
 if((fullscreenWaiting||action!=ReminderAction::Wait||phase==Phase::Preview)&&
  handleFullscreenReminder(t,fullscreenActive()))return;
 switch(action) {
 case ReminderAction::Notify:
  cancelTestFlow();
  showPreview(t);
  break;
 case ReminderAction::Rest:
  cancelTestFlow();
  if(isNoticeTest())destroyToast();
  startRest();
  break;
 case ReminderAction::Wait:break;
 }
}

void updateFullscreenWatch() {
 bool watchReminder=cfg.fullscreen&&(fullscreenWaiting||fullscreenDeferredAt||phase==Phase::Preview);
 bool watchBreak=isWorking()&&!idleLatched&&!pauseStarted&&(fullscreenIdleActive||watchReminder);
 if(testMode||sessionUnavailable()||sessionAwayTick||(!watchBreak&&!watchInstallFullscreen)) {
  stopFullscreenWatch();
  return;
 }
 if(!foregroundWatch)
  foregroundWatch=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,
   fullscreenEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
 HWND window=GetForegroundWindow();
 if(window==watchedWindow)return;
 if(boundsWatch)UnhookWinEvent(boundsWatch);
 boundsWatch=nullptr;
 watchedWindow=window;
 if(window) {
  DWORD owner=0;
  DWORD thread=GetWindowThreadProcessId(window,&owner);
  if(thread)boundsWatch=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,nullptr,
   fullscreenEvent,owner,thread,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
 }
}

UINT workWakeDelay(ULONGLONG t,ULONGLONG idle,ULONGLONG limit=0) {
 constexpr UINT blockedCheck=1000, eventFallback=5000;
 if(!limit)limit=idleLimitMs();
 ULONGLONG delay=idleLatched?activityPollMs:(idle<limit?limit-idle:1);
 UINT fullscreenCheck=foregroundWatch&&boundsWatch?eventFallback:blockedCheck;
 if(fullscreenIdleActive)delay=std::min<ULONGLONG>(delay,fullscreenCheck);
 if((fullscreenDeferredAt||fullscreenWaiting)) {
  ULONGLONG deadline=fullscreenDeferredAt?fullscreenLimitAt():nextRestAt();
  if(deadline<=t)return 1;
  return UINT(std::min({delay,deadline-t,ULONGLONG(fullscreenCheck)}));
 }
 if(!idleLatched) {
  ULONGLONG due=nextRestAt();
  if(phase==Phase::Work)due-=std::min(due,previewLeadMs());
  delay=std::min(delay,due>t?due-t:blockedCheck);
 }
 if(phase==Phase::Preview&&cfg.fullscreen)
  delay=std::min<ULONGLONG>(delay,fullscreenCheck);
 return UINT(delay);
}

void resumeSession(ULONGLONG t,ULONGLONG tick) {
 if(!scheduledRestAt||tick-sessionAwayTick>=idleLimitMs()||idleLatched) {
  resetEyeUse();
  resetWork(t);
 } else if(!pauseStarted) {
  ULONGLONG away=t-sessionAwayClock;
  if(scheduledRestAt)scheduledRestAt+=away;
  if(previewRestAt)previewRestAt+=away;
  if(fullscreenDeferredAt)fullscreenDeferredAt+=away;
 }
 sessionAwayTick=sessionAwayClock=0;
 sessionUnlocked=false;
 fullscreenIdleActive=false;
 lastActivityAt=t;
 beginEyeUse(t);
}

void heartbeat() {
#ifdef EYEREST_DIAGNOSTICS
 ++heartbeatCount;
#endif
 if(sessionUnavailable())return;
 if(watchingActivity&&!activityInputRegistered&&!pauseStarted)pollActivity();
 ULONGLONG t=now();
 if(sessionAwayTick) {
  if(!activityInputRegistered&&!pauseStarted)SetTimer(host,HEARTBEAT,activityPollMs,nullptr);
  return;
 }
 if(!pauseStarted&&nextRestAt()&&!isWorking()&&isMaskTest()&&
  (reminderAction(t,phaseBeforeRest)!=ReminderAction::Wait||
   (fullscreenDeferredAt&&t>=fullscreenLimitAt()))) {
  cancelTestFlow();
  finishRest();
 }
 if(isWorking()) {
  if(pauseStarted)return;
  ULONGLONG idle=idleLatched?idleLimitMs():t-std::min(t,lastActivityAt);
  ULONGLONG limit=workIdleLimit(t,idle,GetForegroundWindow());
  scheduleRest(t,idle,limit);
  updateFullscreenWatch();
  if(idleLatched&&activityInputRegistered)KillTimer(host,HEARTBEAT);
  else if(isWorking()) {
   UINT delay=workWakeDelay(t,idle,limit);
   SetTimer(host,HEARTBEAT,activityInputRegistered?delay:std::min(delay,activityPollMs),nullptr);
  }
 }
 // Cursor movement can be visible even when no usable raw mouse event arrives.
 else if(armed&&maskMouseMoved())beginExit(t);
 else if(phase!=Phase::FadeOut)updateRestClock(t);
 trayTip();
}
HFONT settingsFont=nullptr, settingsHeadingFont=nullptr;
HWND settingsList=nullptr;
HWND settingsTip=nullptr, testTip=nullptr;
constexpr DWORD settingsStyle=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_THICKFRAME|WS_CLIPCHILDREN;
constexpr DWORD settingsExStyle=WS_EX_CONTROLPARENT;
constexpr DWORD testWindowStyle=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_CLIPCHILDREN;
constexpr int settingsDefaultWidth=400, settingsDefaultHeight=500;
constexpr int settingsListId=200;
constexpr UINT_PTR saveFeedbackTimer=1;
constexpr ULONGLONG saveFeedbackMs=500;
ULONGLONG saveFeedbackUntil=0;
constexpr int maskTestId=202, toastTestId=203, fullscreenTestId=204;
constexpr int defaultsId=205, switchStartupId=206, missedTestId=207, openTestsId=208, backFromTestsId=209;
constexpr int flowTestId=210, fullscreenFlowTestId=211, testPreviewHeading=212, testFlowHeading=213, testHintId=214, idleFlowTestId=215;
HFONT testFont=nullptr, testHeadingFont=nullptr;
bool savedStartup=false, offerStartupSwitch=false;
constexpr int fullscreenId=120, startupId=121, advancedId=122;
constexpr int languageId=123, languageLabelId=124, missedNoticeId=125, loginNoticeId=126;
constexpr int autoUpdateId=127, checkUpdateId=128, versionId=129;
struct TestButton {int id; Text label, help;};
constexpr TestButton testButtons[]={
 {maskTestId,Text::TestOverlay,Text::TestOverlayHelp},
 {toastTestId,Text::TestNotice,Text::TestNoticeHelp},
 {fullscreenTestId,Text::TestFullscreenNotice,Text::TestFullscreenNoticeHelp},
 {missedTestId,Text::TestMissedNotice,Text::TestMissedNoticeHelp},
 {flowTestId,Text::TestFullFlow,Text::TestFullFlowHelp},
 {fullscreenFlowTestId,Text::TestFullscreenFlow,Text::TestFullscreenFlowHelp},
 {idleFlowTestId,Text::TestIdleFlow,Text::TestIdleFlowHelp}
};
constexpr int testColumns=2, previewTestCount=4, testCount=int(std::size(testButtons));
enum SettingsHeading { restHeading=400, previewHeading, displayHeading, otherHeading, runningHeading, aboutHeading };
struct SettingsGroup {
 FieldGroup group;
 SettingsHeading id;
 Text title;
 bool advanced=false;
};
constexpr SettingsGroup settingsGroups[]={
 {FieldGroup::Rest,restHeading,Text::Break}, {FieldGroup::Preview,previewHeading,Text::Notice},
 {FieldGroup::Display,displayHeading,Text::Display,true}, {FieldGroup::Other,otherHeading,Text::Other,true},
 {FieldGroup::Running,runningHeading,Text::Running}, {FieldGroup::About,aboutHeading,Text::About}
};
int settingsScroll=0;
RECT delayGuide{}, startupGuide{}, fullscreenIdleGuide{};
bool settingsAdvanced=false, updatingSettingsForm=false;
bool updateCheckInProgress=false, updateCheckRequested=false;
bool scheduledUpdateCheck=false;
DWORD failedUpdateDay=0;
bool downloadingUpdate=false, manualInstall=false;
// Only one check runs at a time. Publish the worker's metadata before waking the UI.
updates::Result checkedRelease;
std::atomic<bool> releaseReady{false};
std::wstring updateStage, cleanupStage;
unsigned cleanupAttempts=0;
void scheduleUpdateCheck(bool checkIfDue=false);
void tryInstallUpdate();

const updates::Version& currentVersion() {
 static const auto version=updates::fileVersion(executablePath.c_str());
 return version;
}

std::wstring currentVersionCaption() {
 const auto& version=currentVersion();
 return std::wstring(tr(Text::CurrentVersion))+L" "+
  (version==updates::Version{}?std::wstring(tr(Text::UnknownVersion)):updates::versionText(version));
}

void updateCheckButton() {
 if(!settingsList)return;
 Text text=Text::CheckUpdates;
 if(updateCheckInProgress)text=Text::CheckingUpdates;
 if(!updateStage.empty())text=downloadingUpdate?Text::DownloadingUpdate:Text::UpdateReady;
 SetDlgItemTextW(settingsList,checkUpdateId,tr(text));
}

std::wstring formatVersionMessage(Text text,const updates::Version& version) {
 wchar_t message[128]{};
 swprintf(message,std::size(message),tr(text),updates::versionText(version).c_str());
 return message;
}

void finishDailyUpdateCheck(bool success) {
 if(!cfg.autoCheckUpdates)return;
 const auto local=updates::localTime();
 if(!success)failedUpdateDay=updates::dayNumber(local);
 else {
  failedUpdateDay=0;
  cfg.nextUpdateCheckDay=updates::followingDay(local);
  saveConfig(false);
 }
 scheduleUpdateCheck();
}

void abandonUpdate(Text error) {
 if(watchInstallFullscreen) {
  watchInstallFullscreen=false;
  updateFullscreenWatch();
 }
 bool manual=manualInstall;
 KillTimer(host,APPLY_UPDATE);
 updates::discardStage(updateStage);
 updateStage.clear();
 downloadingUpdate=false;
 updateCheckButton();
 if(manual) {
  if(!testMode)MessageBoxW(settings?settings:host,tr(error),tr(Text::CheckUpdates),MB_OK|MB_ICONWARNING);
  scheduleUpdateCheck();
 } else finishDailyUpdateCheck(false);
}

struct UpdateDownloadRequest {
 HWND window;
 std::wstring stage;
 updates::Result release;
};

DWORD WINAPI updateDownloadWorker(void* data) {
 auto* request=static_cast<UpdateDownloadRequest*>(data);
 auto result=updates::downloadUpdate(request->stage,request->release);
 if(!PostMessageW(request->window,UPDATE_DOWNLOADED,WPARAM(result),0))updates::discardStage(request->stage);
 delete request;
 return 0;
}

void startUpdateDownload(const updates::Result& release,bool manual) {
 if(!updateStage.empty())return;
 manualInstall=manual;
 updateStage=updates::newStage(executablePath);
 if(updateStage.empty()) {
  abandonUpdate(Text::InstallUpdateFailed);
  return;
 }
 auto* request=new(std::nothrow) UpdateDownloadRequest{host,updateStage,release};
 HANDLE worker=request?CreateThread(nullptr,0,updateDownloadWorker,request,0,nullptr):nullptr;
 if(!worker) {
  delete request;
  abandonUpdate(Text::InstallUpdateFailed);
  return;
 }
 CloseHandle(worker);
 downloadingUpdate=true;
 updateCheckButton();
}

void showUpdateResult(updates::Result release) {
 const auto& latest=release.version;
 auto status=release.status;
 bool manual=updateCheckRequested, automatic=scheduledUpdateCheck&&cfg.autoCheckUpdates;
 scheduledUpdateCheck=updateCheckRequested=updateCheckInProgress=false;
 updateCheckButton();
 const auto& current=currentVersion();
 bool available=status==updates::Status::Found&&current!=updates::Version{}&&latest>current;
 if(automatic&&available) {
  startUpdateDownload(release,false);
  return;
 }
 if(automatic)finishDailyUpdateCheck(status!=updates::Status::Failed);
 if(available) {
  if(manual) {
   std::wstring prompt=formatVersionMessage(Text::NewVersionAvailable,latest);
   if(MessageBoxW(settings?settings:host,prompt.c_str(),tr(Text::CheckUpdates),MB_YESNO|MB_DEFBUTTON2|MB_ICONINFORMATION)==IDYES)
    startUpdateDownload(release,true);
  }
 } else if(manual) {
  Text message=status==updates::Status::NoRelease?Text::NoPublishedRelease:Text::UpdateCheckFailed;
  std::wstring detail=status==updates::Status::Found&&current!=updates::Version{}?
   formatVersionMessage(Text::UpToDate,current):tr(message);
  MessageBoxW(settings?settings:host,detail.c_str(),tr(Text::CheckUpdates),MB_OK|MB_ICONINFORMATION);
 }
}

DWORD WINAPI updateCheckWorker(void* window) {
 checkedRelease=updates::latestRelease();
 releaseReady.store(true,std::memory_order_release);
 PostMessageW(static_cast<HWND>(window),UPDATE_RESULT,0,0);
 return 0;
}

void beginUpdateCheck(bool manual) {
 if(testMode||!updateStage.empty())return;
 updateCheckRequested|=manual;
 scheduledUpdateCheck|=!manual;
 if(updateCheckInProgress)return;
 HANDLE worker=CreateThread(nullptr,0,updateCheckWorker,host,0,nullptr);
 if(!worker) {
  showUpdateResult({});
  return;
 }
 CloseHandle(worker);
 updateCheckInProgress=true;
 updateCheckButton();
}

void scheduleUpdateCheck(bool checkIfDue) {
 if(testMode||!host)return;
 KillTimer(host,AUTO_UPDATE);
 if(!cfg.autoCheckUpdates) {
  failedUpdateDay=0;
  return;
 }
 if(suspended||scheduledUpdateCheck||!updateStage.empty())return;
 const auto local=updates::localTime();
 if(!cfg.nextUpdateCheckDay) {
  cfg.nextUpdateCheckDay=updates::dayNumber(local);
  saveConfig(false);
 }
 DWORD day=updates::targetDay(local,cfg.nextUpdateCheckDay,failedUpdateDay);
 if(updates::checkDue(local,day)) {
  if(checkIfDue)beginUpdateCheck(false);
  else SetTimer(host,AUTO_UPDATE,1,nullptr);
 } else SetTimer(host,AUTO_UPDATE,updates::delayUntilCheck(day),nullptr);
}

HWND control(HWND parent,const wchar_t* cls,const wchar_t* title,DWORD style,int id,bool visible=true) {
 return CreateWindowExW(wcscmp(cls,L"EDIT")==0?WS_EX_CLIENTEDGE:0,cls,title,
  WS_CHILD|(visible?WS_VISIBLE:0)|WS_CLIPSIBLINGS|style,0,0,0,0,parent,reinterpret_cast<HMENU>(INT_PTR(id)),instance,nullptr);
}

bool digit(wchar_t ch) { return ch>=L'0'&&ch<=L'9'; }

bool digitsOnly(const wchar_t* input) {
 return !input||input[wcsspn(input,L"0123456789")]==L'\0';
}

WNDPROC editProc=nullptr;
WNDPROC languageComboProc=nullptr;

LRESULT CALLBACK LanguageComboProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 if(msg==WM_MOUSEWHEEL) {
  if(SendMessageW(w,CB_GETDROPPEDSTATE,0,0))return 0;
  return SendMessageW(GetParent(w),msg,wp,lp);
 }
 return CallWindowProcW(languageComboProc,w,msg,wp,lp);
}

LRESULT CALLBACK IntegerEditProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 if(msg==WM_CHAR&&wp>=L' '&&wp!=0x7f&&!digit(wchar_t(wp)))return 0;
 if((msg==WM_SETTEXT||msg==EM_REPLACESEL)&&!digitsOnly(reinterpret_cast<const wchar_t*>(lp)))return FALSE;
 if(msg==WM_PASTE) {
  if(!OpenClipboard(w))return 0;
  HGLOBAL data=GetClipboardData(CF_UNICODETEXT);
  if(data) {
   auto input=static_cast<const wchar_t*>(GlobalLock(data));
   if(input) {
    if(digitsOnly(input))SendMessageW(w,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(input));
    GlobalUnlock(data);
   }
  }
  CloseClipboard();
  return 0;
 }
 return CallWindowProcW(editProc,w,msg,wp,lp);
}

bool readField(const Field& f,int& value) {
 wchar_t buffer[64]{};
 HWND edit=GetDlgItem(settingsList,f.id);
 if(GetWindowTextLengthW(edit)>=64||!GetWindowTextW(edit,buffer,64)||!digitsOnly(buffer))return false;
 value=0;
 for(const wchar_t* ch=buffer;*ch;++ch) {
  value=value*10+(*ch-L'0');
  if(value>f.max)return false;
 }
 return value>=f.min;
}

constexpr UINT layoutPositionFlags=SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOREDRAW|SWP_NOCOPYBITS;

template<class Arrange>
void positionControls(int count,Arrange arrange) {
 // DeferWindowPos requires siblings. Arrange list rows and window buttons separately.
 HDWP batch=BeginDeferWindowPos(count);
 if(batch) {
  arrange([&](HWND child,int x,int y,int width,int height) {
   if(batch&&child)
    batch=DeferWindowPos(batch,child,nullptr,x,y,width,height,layoutPositionFlags);
  });
  if(batch&&EndDeferWindowPos(batch))return;
 }
 arrange([](HWND child,int x,int y,int width,int height) {
  if(child)SetWindowPos(child,nullptr,x,y,width,height,layoutPositionFlags);
 });
}

bool settingsChecked(int id) {
 return SendDlgItemMessageW(settingsList,id,BM_GETCHECK,0,0)==BST_CHECKED;
}

int settingsFontSize() {return std::max(14,int(std::abs(systemUiFont.lfHeight)));}
int sideBySideWidth() {return MulDiv(390,settingsFontSize(),14);}
int actionButtonHeight() {return settingsFontSize()+24;}

constexpr int testMinWidth=264, testMargin=16, testGap=8, testSectionGap=14, testFooterGap=16;
int testHeadingHeight() {return settingsFontSize()+12;}
int testLabelHeight(HWND w,HFONT face,int width,Text label) {
 RECT bounds{0,0,std::max(1,width),0};
 HDC dc=GetDC(w);
 if(!dc)return scale(w,2*settingsFontSize()+8);
 HGDIOBJ old=face?SelectObject(dc,face):nullptr;
 DrawTextW(dc,tr(label),-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
 if(old&&old!=HGDI_ERROR)SelectObject(dc,old);
 ReleaseDC(w,dc);
 return bounds.bottom+scale(w,4);
}
int testSectionHeight(int buttons) {
 int rows=(buttons+testColumns-1)/testColumns;
 return testHeadingHeight()+rows*actionButtonHeight()+std::max(0,rows-1)*testGap;
}

int testClientHeight() {
 return 2*testMargin+testSectionHeight(previewTestCount)+testSectionHeight(testCount-previewTestCount)+
  testSectionGap+testFooterGap+actionButtonHeight();
}

int testFlowHeadingHeight(HWND w,HFONT face,int width) {
 return std::max(scale(w,testHeadingHeight()),testLabelHeight(w,face,width,Text::FlowTests));
}

int testPageHeight(HWND w,HFONT face,HFONT headingFont) {
 int narrowWidth=scale(w,testMinWidth)-2*scale(w,testMargin);
 return scale(w,testClientHeight()+testGap)-scale(w,testHeadingHeight())+
  testFlowHeadingHeight(w,headingFont,narrowWidth)+testLabelHeight(w,face,narrowWidth,Text::TestPageHint);
}

RECT frameForClient(DWORD style,DWORD exStyle,UINT dpi,int width,int height) {
 RECT rect{0,0,MulDiv(width,dpi,96),MulDiv(height,dpi,96)};
 AdjustWindowRectExForDpi(&rect,style,FALSE,exStyle,dpi);
 return rect;
}

void layoutTestPage(HWND w) {
 RECT area{};
 GetClientRect(w,&area);
 UINT dpi=dpiOf(w);
 auto px=[dpi](int n){return MulDiv(n,dpi,96);};
 int margin=px(testMargin), gap=px(testGap), width=std::max(1,int(area.right)-2*margin);
 int columnWidth=std::max(1,(width-gap*(testColumns-1))/testColumns);
 int hintHeight=testLabelHeight(w,testFont,width,Text::TestPageHint);
 int headingHeight=px(testHeadingHeight()), flowHeadingHeight=testFlowHeadingHeight(w,testHeadingFont,width);
 bool showHint=area.bottom>=px(testClientHeight()+testGap)-headingHeight+flowHeadingHeight+hintHeight;
 int buttonHeight=actionButtonHeight();
 positionControls(testCount+4,[&](auto place) {
  auto section=[&](int title,int first,int count,int top,int titleHeight) {
   place(GetDlgItem(w,title),margin,top,width,titleHeight);
   for(int i=0;i<count;++i)
    place(GetDlgItem(w,testButtons[first+i].id),margin+i%testColumns*(columnWidth+gap),
     top+titleHeight+px(i/testColumns*(buttonHeight+testGap)),columnWidth,px(buttonHeight));
  };
  int y=margin;
  if(showHint) {
   place(GetDlgItem(w,testHintId),margin,y,width,hintHeight);
   y+=hintHeight+gap;
  }
  section(testPreviewHeading,0,previewTestCount,y,headingHeight);
  y+=px(testSectionHeight(previewTestCount)+testSectionGap);
  section(testFlowHeading,previewTestCount,testCount-previewTestCount,y,flowHeadingHeight);
  place(GetDlgItem(w,backFromTestsId),area.right-margin-columnWidth,
   area.bottom-px(testMargin+buttonHeight),columnWidth,px(buttonHeight));
 });
 ShowWindow(GetDlgItem(w,testHintId),showHint?SW_SHOWNA:SW_HIDE);
 RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}

void layoutSettings(HWND w,bool listOnly=false) {
 if(!settingsList)return;
#ifdef EYEREST_DIAGNOSTICS
 ++settingsLayoutCount;
#endif
 UINT dpi=dpiOf(w);
 auto px=[dpi](int n){return MulDiv(n,dpi,96);};
 RECT client{};
 GetClientRect(w,&client);
 int width=client.right, height=client.bottom;
 int fontExtra=settingsFontSize()-14;
 int header=px(52+fontExtra), footer=px(56+fontExtra);
 if(!listOnly)
  SetWindowPos(settingsList,nullptr,0,header,width,std::max(1,height-header-footer),layoutPositionFlags);

 RECT list{};
 GetClientRect(settingsList,&list);
 bool narrow=width<px(sideBySideWidth());
 int row=px(narrow?72+3*fontExtra:34+fontExtra), top=px(10);
 int heading=px(35+fontExtra), gap=px(16), choice=px(32+fontExtra);
 int captionHeight=px(narrow?36+2*fontExtra:24+fontExtra), compactInputGap=px(3);
 int healthExtra=narrow&&cfg.language==Language::English?px(14):0;
 int fullscreenIdleExtra=settingsAdvanced&&narrow&&cfg.language==Language::English?px(14):0;
 int buttonRow=px(43+fontExtra);
 int updateRow=px(narrow?62+3*fontExtra:40+2*fontExtra);
 bool showDelay=settingsChecked(fullscreenId);
 bool startupChildren=settingsChecked(startupId);
 bool showStartupSwitch=startupChildren&&offerStartupSwitch;
 int startupExtra=startupChildren&&narrow&&cfg.language==Language::English?px(14):0;
 int extraButtons=int(showStartupSwitch);
 int visibleFields=int(std::count_if(fields,fields+fieldCount,[&](const Field& f) {
  return f.id==maxDelayId?showDelay:settingsAdvanced||!f.advanced;
 }));
 int groups=int(std::count_if(std::begin(settingsGroups),std::end(settingsGroups),[](const SettingsGroup& group) {
  return settingsAdvanced||!group.advanced;
 }));
 int content=top+groups*heading+(visibleFields+1)*row+(3+int(startupChildren)+int(settingsAdvanced))*choice+
  healthExtra+startupExtra+fullscreenIdleExtra+
  extraButtons*buttonRow+(groups-1)*gap+updateRow+choice+px(12);
 SCROLLINFO scroll{sizeof(scroll),SIF_RANGE|SIF_PAGE|SIF_POS};
 scroll.nMax=content-1;
 scroll.nPage=list.bottom;
 scroll.nPos=settingsScroll;
 SetScrollInfo(settingsList,SB_VERT,&scroll,FALSE);
 scroll.fMask=SIF_POS;
 GetScrollInfo(settingsList,SB_VERT,&scroll);
 settingsScroll=scroll.nPos;
 GetClientRect(settingsList,&list);

 int margin=px(16);
 int fieldWidth=narrow?std::max(1,int(list.right)-2*margin):px(84);
 int fieldX=narrow?margin:list.right-margin-fieldWidth;
 int labelWidth=std::max(1,int(list.right)-2*margin);
 int captionWidth=narrow?fieldWidth:std::max(1,fieldX-2*margin);
 HDC captionDC=narrow&&settingsFont?GetDC(settingsList):nullptr;
 HGDIOBJ previousFont=captionDC?SelectObject(captionDC,settingsFont):nullptr;
 auto labelHeight=[&](const wchar_t* text,int width) {
  if(!captionDC)return captionHeight;
  RECT bounds{0,0,width,0};
  int height=DrawTextW(captionDC,text,-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
  return height>0?std::min(height,captionHeight):captionHeight;
 };
 positionControls(visibleFields*2+groups+8+extraButtons+int(startupChildren)+int(settingsAdvanced),[&](auto place) {
  int y=top-settingsScroll;
  auto button=[&](int id,int indent=0) {
   place(GetDlgItem(settingsList,id),margin+indent,y,std::max(1,labelWidth-indent),px(38+fontExtra));
   y+=buttonRow;
  };
  auto label=[&](int id,Text title,int left,int width) {
   int height=labelHeight(tr(title),width);
   int offset=narrow?captionHeight-height:px(5);
   place(GetDlgItem(settingsList,id),left,y+offset,width,height);
  };
  auto field=[&](int index,int indent=0) {
   label(301+index,fields[index].label,margin+indent,std::max(1,captionWidth-indent));
   int editIndent=narrow?indent:0;
   place(GetDlgItem(settingsList,fields[index].id),fieldX+editIndent,
    y+(narrow?captionHeight+compactInputGap:0),std::max(1,fieldWidth-editIndent),px(26+fontExtra));
   y+=row;
  };
  auto checkbox=[&](int id,int extra=0,int indent=0) {
   place(GetDlgItem(settingsList,id),margin+indent,y,std::max(1,labelWidth-indent),px(26+fontExtra)+extra);
   y+=choice+extra;
  };
  auto childOptions=[&](RECT& guide,auto addOptions) {
   int start=y, guideX=margin+px(8);
   addOptions(px(20));
   guide={guideX,start+px(2),guideX+std::max(1,px(1)),y-px(5)};
  };
  delayGuide=startupGuide=fullscreenIdleGuide={};
  for(const SettingsGroup& group:settingsGroups) {
   if(group.advanced&&!settingsAdvanced)continue;
   if(group.id!=restHeading)y+=gap;
   place(GetDlgItem(settingsList,group.id),margin,y,labelWidth,px(30+fontExtra));
   y+=heading;
   for(int i=0;i<fieldCount;++i) {
    if(i!=maxDelayIndex&&fields[i].group==group.group&&(!fields[i].advanced||settingsAdvanced)) {
     field(i);
     if(i==idleIndex)childOptions(fullscreenIdleGuide,[&](int indent){checkbox(fullscreenIdleId,fullscreenIdleExtra,indent);});
    }
   }
   if(group.group==FieldGroup::Rest) {
    checkbox(fullscreenId);
    if(showDelay)childOptions(delayGuide,[&](int indent){field(maxDelayIndex,indent);});
    checkbox(missedNoticeId,healthExtra);
   } else if(group.group==FieldGroup::Running) {
    int comboWidth=narrow?fieldWidth:px(108), comboX=fieldX+fieldWidth-comboWidth;
    int languageCaptionWidth=narrow?fieldWidth:std::max(1,comboX-2*margin);
    label(languageLabelId,Text::Language,margin,languageCaptionWidth);
    place(GetDlgItem(settingsList,languageId),comboX,
     y+(narrow?captionHeight+compactInputGap:0),comboWidth,px(104));
    y+=row;
    checkbox(startupId);
    if(startupChildren)childOptions(startupGuide,[&](int indent) {
     checkbox(loginNoticeId,startupExtra,indent);
     if(showStartupSwitch)button(switchStartupId,indent);
    });
   } else if(group.group==FieldGroup::About) {
    int checkWidth=std::min(px(124+fontExtra),std::max(1,labelWidth*2/5));
    int checkX=margin+labelWidth-checkWidth;
    int controlHeight=updateRow-px(5);
    place(GetDlgItem(settingsList,versionId),margin,y+px(5),std::max(1,checkX-margin-px(8)),controlHeight-px(5));
    place(GetDlgItem(settingsList,checkUpdateId),checkX,y,checkWidth,controlHeight);
    y+=updateRow;
    checkbox(autoUpdateId);
   }
  }
 });
 if(captionDC) {
  if(previousFont&&previousFont!=HGDI_ERROR)SelectObject(captionDC,previousFont);
  ReleaseDC(settingsList,captionDC);
 }

 constexpr UINT repaintLayout=RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN;
 if(listOnly) {
  RedrawWindow(settingsList,nullptr,nullptr,repaintLayout);
  return;
 }
 int actionY=height-footer+px(9), actionHeight=px(actionButtonHeight()), actionGap=px(8);
 constexpr int actionIds[]={IDOK,defaultsId,openTestsId};
 constexpr int actionCount=int(std::size(actionIds));
 int actionWidth=std::clamp((width-2*margin-(actionCount-1)*actionGap)/actionCount,1,px(112));
 positionControls(1+actionCount,[&](auto place) {
  place(GetDlgItem(w,advancedId),margin,px(10),std::max(1,width-2*margin),px(34+fontExtra));
  int x=width-margin-actionWidth;
  for(int id:actionIds) {
   place(GetDlgItem(w,id),x,actionY,actionWidth,actionHeight);
   x-=actionWidth+actionGap;
  }
 });

 // Paint the new layout, including the areas vacated by the old controls.
 RedrawWindow(w,nullptr,nullptr,repaintLayout);

}

void showStartupChildren() {
 bool checked=settingsChecked(startupId);
 ShowWindow(GetDlgItem(settingsList,loginNoticeId),checked?SW_SHOWNA:SW_HIDE);
 ShowWindow(GetDlgItem(settingsList,switchStartupId),checked&&offerStartupSwitch?SW_SHOWNA:SW_HIDE);
}

void showDelaySettings() {
 int command=settingsChecked(fullscreenId)?SW_SHOWNA:SW_HIDE;
 for(int id:{301+maxDelayIndex,maxDelayId})
  ShowWindow(GetDlgItem(settingsList,id),command);
}

void setAdvancedSettings(HWND w,bool expanded) {
 settingsAdvanced=expanded;
 SendDlgItemMessageW(w,advancedId,BM_SETCHECK,expanded?BST_CHECKED:BST_UNCHECKED,0);
 SetDlgItemTextW(w,advancedId,tr(expanded?Text::AdvancedExpanded:Text::AdvancedCollapsed));
 if(expanded)layoutSettings(w);
 int command=expanded?SW_SHOWNA:SW_HIDE;
 for(const SettingsGroup& group:settingsGroups)
  if(group.advanced)ShowWindow(GetDlgItem(settingsList,group.id),command);
 for(int i=0;i<fieldCount;++i) {
  if(!fields[i].advanced)continue;
  ShowWindow(GetDlgItem(settingsList,301+i),command);
  ShowWindow(GetDlgItem(settingsList,fields[i].id),command);
 }
 ShowWindow(GetDlgItem(settingsList,fullscreenIdleId),command);
 if(!expanded)layoutSettings(w);
}

void applyTestLanguage(HWND w,bool create=false);

HWND createTooltips(HWND owner) {
 INITCOMMONCONTROLSEX common{sizeof(common),ICC_BAR_CLASSES};
 InitCommonControlsEx(&common);
 HWND tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_NOPREFIX,
  CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,owner,nullptr,instance,nullptr);
 if(tip)SendMessageW(tip,TTM_SETMAXTIPWIDTH,0,scale(owner,300));
 return tip;
}

void setTooltip(HWND tip,HWND parent,int id,Text help,bool create) {
 if(!tip)return;
 TOOLINFOW tool{sizeof(tool)};
 tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
 tool.hwnd=parent;
 tool.uId=reinterpret_cast<UINT_PTR>(GetDlgItem(parent,id));
 tool.lpszText=const_cast<wchar_t*>(tr(help));
 if(tool.uId)SendMessageW(tip,create?TTM_ADDTOOLW:TTM_UPDATETIPTEXTW,0,reinterpret_cast<LPARAM>(&tool));
}

void updateSettingsTips(HWND settingsWindow,bool create=false) {
 for(int i=0;i<fieldCount;++i) {
  setTooltip(settingsTip,settingsList,301+i,fields[i].help,create);
  setTooltip(settingsTip,settingsList,fields[i].id,fields[i].help,create);
 }
 constexpr struct {int id; Text help;} rows[]={
  {fullscreenId,Text::DelayFullscreenHelp}, {fullscreenIdleId,Text::FullscreenIdleHelp},
  {missedNoticeId,Text::MissedBreakNoticeHelp}, {languageLabelId,Text::LanguageHelp},
  {languageId,Text::LanguageHelp}, {startupId,Text::LaunchAtLoginHelp},
  {loginNoticeId,Text::LoginNoticeHelp}, {switchStartupId,Text::SwitchStartupHelp},
  {autoUpdateId,Text::AutoCheckUpdatesHelp}, {checkUpdateId,Text::CheckUpdatesHelp}
 };
 for(auto row:rows)setTooltip(settingsTip,settingsList,row.id,row.help,create);
 setTooltip(settingsTip,settingsWindow,advancedId,Text::AdvancedHelp,create);
}

void applySettingsLanguage(HWND w) {

 SetDlgItemTextW(w,advancedId,tr(settingsAdvanced?Text::AdvancedExpanded:Text::AdvancedCollapsed));
 for(const SettingsGroup& group:settingsGroups)
  SetDlgItemTextW(settingsList,group.id,tr(group.title));
 for(int i=0;i<fieldCount;++i)SetDlgItemTextW(settingsList,301+i,tr(fields[i].label));
 SetDlgItemTextW(settingsList,languageLabelId,tr(Text::Language));
 SetDlgItemTextW(settingsList,fullscreenId,tr(Text::DelayFullscreen));
 SetDlgItemTextW(settingsList,fullscreenIdleId,tr(Text::FullscreenIdle));
 updateSettingsTips(w);
 SetDlgItemTextW(settingsList,missedNoticeId,tr(Text::MissedBreakNotice));
 SetDlgItemTextW(settingsList,startupId,tr(Text::LaunchAtLogin));
 SetDlgItemTextW(w,openTestsId,tr(Text::OpenTests));
 SetDlgItemTextW(settingsList,loginNoticeId,tr(Text::LoginNotice));
 SetDlgItemTextW(w,defaultsId,tr(Text::RestoreDefaults));
 SetDlgItemTextW(settingsList,switchStartupId,tr(Text::SwitchStartup));
 SetDlgItemTextW(settingsList,autoUpdateId,tr(Text::AutoCheckUpdates));
 SetDlgItemTextW(settingsList,versionId,currentVersionCaption().c_str());
 updateCheckButton();
 SetDlgItemTextW(w,IDOK,tr(saveFeedbackUntil>now()?Text::Saved:Text::SaveSettings));
 if(testWindow) {
  applyTestLanguage(testWindow);
  layoutTestPage(testWindow);
 }
}

Language settingsLanguage() {
 LRESULT selection=SendDlgItemMessageW(settingsList,languageId,CB_GETCURSEL,0,0);
 if(selection!=CB_ERR) {
  LRESULT language=SendDlgItemMessageW(settingsList,languageId,CB_GETITEMDATA,WPARAM(selection),0);
  if(language!=CB_ERR)return static_cast<Language>(language);
 }
 return cfg.language;
}

enum class SettingsInput { Save, MaskTest, NoticeTest, DeferredTest, MissedTest, IdleTest };

bool readSettingsDraft(HWND w,SettingsInput use,Config& draft) {
 for(const Field& f:fields) {
  auto member=f.member;
  if(use==SettingsInput::MaskTest&&member!=&Config::rest&&member!=&Config::mouse&&
   member!=&Config::opacity&&member!=&Config::fadeIn&&member!=&Config::fadeOut)continue;
  if(f.id==maxDelayId&&!settingsChecked(fullscreenId))continue;
  bool toastField=member==&Config::opacity||member==&Config::toastIn||
   member==&Config::toastHold||member==&Config::toastOut;
  if(use==SettingsInput::NoticeTest&&!toastField&&member!=&Config::work&&member!=&Config::preview)
   continue;
  if(use==SettingsInput::DeferredTest&&!toastField&&f.id!=maxDelayId)continue;
  if(use==SettingsInput::MissedTest&&!toastField&&member!=&Config::work)continue;
  if(use==SettingsInput::IdleTest&&!toastField&&member!=&Config::mouse)continue;
  int value=0;
  int max=f.member==&Config::idle?draft.work-1:f.max;
  if(!readField(f,value)||value>max) {
   if(f.advanced&&!settingsAdvanced)setAdvancedSettings(w,true);
   if(!testMode) {
    wchar_t message[256]{};
    if(f.member==&Config::idle)swprintf(message,std::size(message),tr(Text::IdleRange),max);
    else swprintf(message,256,tr(Text::CheckRange),tr(f.label),f.min,max);
    MessageBoxW(w,message,tr(Text::InvalidValue),MB_OK|MB_ICONWARNING);
   }
   if(!testMode)SetForegroundWindow(w);
   SetFocus(GetDlgItem(settingsList,f.id));
   return false;
  }
  draft.*member=value*f.unit;
 }
 if(use==SettingsInput::Save)draft.fullscreenIdleExempt=settingsChecked(fullscreenIdleId);
 return true;
}

bool settingsChanged() {
 if(settingsChecked(fullscreenId)!=cfg.fullscreen||
  settingsChecked(fullscreenIdleId)!=cfg.fullscreenIdleExempt||
  settingsChecked(autoUpdateId)!=cfg.autoCheckUpdates||
  settingsChecked(missedNoticeId)!=cfg.missedNotice||settingsChecked(startupId)!=savedStartup||
  (settingsChecked(startupId)&&settingsChecked(loginNoticeId)!=cfg.loginNotice))return true;
 for(const Field& f:fields) {
  if(f.id==maxDelayId&&!settingsChecked(fullscreenId))continue;
  int value=0;
  if(!readField(f,value)||value*f.unit!=cfg.*f.member)return true;
 }
 return false;
}

void requestInstallRetry() {
 if(host&&!downloadingUpdate&&!updateStage.empty())SetTimer(host,APPLY_UPDATE,1,nullptr);
}

void tryInstallUpdate() {
 KillTimer(host,APPLY_UPDATE);
 if(updateStage.empty()||downloadingUpdate)return;
 if(!manualInstall&&!cfg.autoCheckUpdates) {
  abandonUpdate(Text::InstallUpdateFailed);
  return;
 }
 ULONGLONG t=now();
 bool busy=phase!=Phase::Work||toast||idleLatched||fullscreenDeferredAt||fullscreenWaiting||
  sessionUnavailable()||sessionAwayTick||testWindow||(!pauseStarted&&nextRestAt()<=t+10000)||
  (settings&&(!manualInstall||settingsChanged()));
 bool fullscreen=!busy&&!manualInstall&&fullscreenWindow(GetForegroundWindow());
 if(fullscreen!=watchInstallFullscreen) {
  watchInstallFullscreen=fullscreen;
  updateFullscreenWatch();
 }
 if(busy||fullscreen) {
  SetTimer(host,APPLY_UPDATE,60000,nullptr);
  return;
 }
 updates::ResumeState state{t,scheduledRestAt,lastActivityAt,eyeUseStart,eyeUseMs,pauseStarted,manualInstall?0u:1u};
 if(!updates::startInstaller(executablePath,updateStage,state)) {
  abandonUpdate(Text::InstallUpdateFailed);
  return;
 }
 updateStage.clear();
 DestroyWindow(host);
}

void updateSettingsCaption(HWND w) {
 std::wstring caption=appCaption(Text::Settings);
 if(settingsChanged())caption+=L" *";
 SetWindowTextW(w,caption.c_str());
}

void switchSettingsLanguage(HWND w) {
 Language language=settingsLanguage();
 if(language==cfg.language)return;
 if(!WritePrivateProfileStringW(L"EyeRest",L"Language",languageKey(language),ini.c_str())) {
  SendDlgItemMessageW(settingsList,languageId,CB_SETCURSEL,WPARAM(cfg.language),0);
  if(!testMode)MessageBoxW(w,tr(Text::ConfigWriteFailed),appCaption(Text::SaveFailed).c_str(),MB_OK|MB_ICONWARNING);
  return;
 }
 cfg.language=maskTestConfig.language=noticeTestConfig.language=flowConfig.language=language;
 applySettingsLanguage(w);
 layoutSettings(w,true);
 updateSettingsCaption(w);
 refreshHistoryWindow();
 trayTip();
 for(const Overlay& mask:masks)SetWindowTextW(mask.background,appCaption(Text::Break,language).c_str());
 repaintText();
 if(toast) {
  SetWindowTextW(toast,appCaption(Text::Notice,language).c_str());
  drawToastText();
 }
}

void fillSettingsDefaults(HWND w) {
 Config defaults;
 updatingSettingsForm=true;
 for(const Field& f:fields)
  SetDlgItemTextW(settingsList,f.id,std::to_wstring(defaults.*f.member/f.unit).c_str());
 SendDlgItemMessageW(settingsList,fullscreenId,BM_SETCHECK,defaults.fullscreen?BST_CHECKED:BST_UNCHECKED,0);
 SendDlgItemMessageW(settingsList,fullscreenIdleId,BM_SETCHECK,defaults.fullscreenIdleExempt?BST_CHECKED:BST_UNCHECKED,0);
 SendDlgItemMessageW(settingsList,missedNoticeId,BM_SETCHECK,defaults.missedNotice?BST_CHECKED:BST_UNCHECKED,0);
 SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_UNCHECKED,0);
 SendDlgItemMessageW(settingsList,loginNoticeId,BM_SETCHECK,defaults.loginNotice?BST_CHECKED:BST_UNCHECKED,0);
 SendDlgItemMessageW(settingsList,autoUpdateId,BM_SETCHECK,defaults.autoCheckUpdates?BST_CHECKED:BST_UNCHECKED,0);
 updatingSettingsForm=false;
 showDelaySettings();
 showStartupChildren();
 layoutSettings(w,true);
 updateSettingsCaption(w);
}

void updateSettingsFont(HWND w) {
 HFONT replacement=font(w,settingsFontSize());
 EnumChildWindows(w,[](HWND child,LPARAM value)->BOOL{
  SendMessageW(child,WM_SETFONT,static_cast<WPARAM>(value),FALSE);
  return TRUE;
 },reinterpret_cast<LPARAM>(replacement));
 HFONT headingFont=font(w,settingsFontSize()+3,FW_SEMIBOLD);
 if(headingFont) {
  SendDlgItemMessageW(w,advancedId,WM_SETFONT,reinterpret_cast<WPARAM>(headingFont),FALSE);
  for(const SettingsGroup& group:settingsGroups)
   SendDlgItemMessageW(settingsList,group.id,WM_SETFONT,reinterpret_cast<WPARAM>(headingFont),FALSE);
 }
 if(settingsFont)DeleteObject(settingsFont);
 if(settingsHeadingFont)DeleteObject(settingsHeadingFont);
 settingsFont=replacement;
 settingsHeadingFont=headingFont;
}

void fitSettings(HWND w,HMONITOR monitor,UINT dpi,const RECT* proposed=nullptr) {
 MONITORINFO info{sizeof(info)};
 if(!GetMonitorInfoW(monitor,&info))return;
 const RECT frame=frameForClient(settingsStyle,settingsExStyle,dpi,settingsDefaultWidth,settingsDefaultHeight);
 const RECT& work=info.rcWork;
 int width=proposed?proposed->right-proposed->left:frame.right-frame.left;
 int height=proposed?proposed->bottom-proposed->top:frame.bottom-frame.top;
 width=std::clamp(width,1,int(work.right-work.left));
 height=std::clamp(height,1,int(work.bottom-work.top));
 int x=proposed?proposed->left:work.left+(work.right-work.left-width)/2;
 int y=proposed?proposed->top:work.top+(work.bottom-work.top-height)/2;
 SetWindowPos(w,nullptr,std::clamp(x,int(work.left),int(work.right)-width),
  std::clamp(y,int(work.top),int(work.bottom)-height),width,height,SWP_NOZORDER|SWP_NOACTIVATE);
}

void scrollSettings(HWND list,int target) {
 // SetScrollInfo clamps to the current page, including when tabbing into a field.
 SCROLLINFO scroll{sizeof(scroll),SIF_POS};
 scroll.nPos=target;
 int next=SetScrollInfo(list,SB_VERT,&scroll,TRUE);
 int dy=settingsScroll-next;
 if(!dy)return;
 settingsScroll=next;
 for(RECT* guide:{&delayGuide,&startupGuide,&fullscreenIdleGuide})OffsetRect(guide,0,dy);
 // A null scroll rectangle moves every child, including rows outside the viewport.
 ScrollWindow(list,0,dy,nullptr,nullptr);
}

LRESULT CALLBACK SettingsListProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 HWND parent=GetParent(w);
 if(msg==WM_PAINT) {
  PAINTSTRUCT paint{};
  HDC dc=BeginPaint(w,&paint);
  for(const RECT& guide:{delayGuide,startupGuide,fullscreenIdleGuide})
   if(!IsRectEmpty(&guide))FillRect(dc,&guide,GetSysColorBrush(COLOR_3DSHADOW));
  EndPaint(w,&paint);
  return 0;
 }
 if(msg==WM_CTLCOLORSTATIC) {
  HDC dc=reinterpret_cast<HDC>(wp);
  SetTextColor(dc,GetSysColor(COLOR_WINDOWTEXT));
  SetBkColor(dc,GetSysColor(COLOR_WINDOW));
  return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
 }
 if(parent==settings&&!updatingSettingsForm&&msg==WM_COMMAND&&
  LOWORD(wp)==languageId&&HIWORD(wp)==CBN_SELCHANGE) {
  switchSettingsLanguage(parent);
  return 0;
 }
 if(parent==settings&&!updatingSettingsForm&&msg==WM_COMMAND&&(HIWORD(wp)==EN_CHANGE||
  (HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)==fullscreenId||LOWORD(wp)==missedNoticeId||
   LOWORD(wp)==startupId||LOWORD(wp)==loginNoticeId||LOWORD(wp)==fullscreenIdleId||LOWORD(wp)==autoUpdateId))))
  updateSettingsCaption(parent);
 if(msg==WM_COMMAND&&HIWORD(wp)==BN_CLICKED) {
  if(LOWORD(wp)==fullscreenId) {
   showDelaySettings();
   layoutSettings(parent,true);
  } else if(LOWORD(wp)==startupId) {
   showStartupChildren();
   layoutSettings(parent,true);
  }
 }
 if(msg==WM_COMMAND&&HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)==switchStartupId||LOWORD(wp)==checkUpdateId))
  return SendMessageW(parent,msg,wp,lp);
 if(msg==WM_COMMAND&&(HIWORD(wp)==EN_SETFOCUS||HIWORD(wp)==BN_SETFOCUS||
  (LOWORD(wp)==languageId&&HIWORD(wp)==CBN_SETFOCUS))) {
   RECT field{}, area{};
   GetWindowRect(reinterpret_cast<HWND>(lp),&field);
   MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&field),2);
   GetClientRect(w,&area);
   if(field.top<0)scrollSettings(w,settingsScroll+field.top-scale(parent,4));
   else if(field.bottom>area.bottom)scrollSettings(w,settingsScroll+field.bottom-area.bottom+scale(parent,4));
   return 0;
 }
 if(msg==WM_VSCROLL||msg==WM_MOUSEWHEEL) {
  SCROLLINFO si{sizeof(si),SIF_ALL};
  if(!GetScrollInfo(w,SB_VERT,&si))return 0;
  int page=int(si.nPage);
  int last=std::max(si.nMin,si.nMax-std::max(0,page-1));
  int target=si.nPos, step=scale(parent,34);
  if(msg==WM_MOUSEWHEEL)target-=MulDiv(GET_WHEEL_DELTA_WPARAM(wp),3*step,WHEEL_DELTA);
  else switch(LOWORD(wp)) {
   case SB_LINEUP:target-=step;break;
   case SB_LINEDOWN:target+=step;break;
   case SB_PAGEUP:target-=page;break;
   case SB_PAGEDOWN:target+=page;break;
   case SB_THUMBPOSITION:
   case SB_THUMBTRACK:target=si.nTrackPos;break;
   case SB_TOP:target=si.nMin;break;
   case SB_BOTTOM:target=last;break;
  }
  target=std::clamp(target,si.nMin,last);
  if(target!=si.nPos)scrollSettings(w,target);
  return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}

bool saveSettings(HWND w) {
 Config next=cfg;
 if(!readSettingsDraft(w,SettingsInput::Save,next))return false;
 next.fullscreen=settingsChecked(fullscreenId);
 next.missedNotice=settingsChecked(missedNoticeId);
 next.autoCheckUpdates=settingsChecked(autoUpdateId);
 if(next.autoCheckUpdates!=cfg.autoCheckUpdates||(next.autoCheckUpdates&&!next.nextUpdateCheckDay))
  next.nextUpdateCheckDay=next.autoCheckUpdates?updates::dayNumber(updates::localTime()):0;
 bool startupEnabled=settingsChecked(startupId);
 next.loginNotice=settingsChecked(loginNoticeId);
 std::wstring previousStartup=readStartupTarget();
 bool startupWasEnabled=startupTargetsThisCopy(previousStartup);
 bool startupChanged=startupEnabled!=savedStartup&&startupEnabled!=startupWasEnabled;
 if(startupChanged&&!writeStartupTarget(startupEnabled?executablePath:L"")) {
  if(!testMode)MessageBoxW(w,tr(Text::StartupWriteFailed),appCaption(Text::SaveFailed).c_str(),MB_OK|MB_ICONWARNING);
  return false;
 }
 Config before=cfg;
 cfg=next;
 if(!saveConfig()) {
  cfg=before;
  if(startupChanged&&!writeStartupTarget(previousStartup)&&!testMode)
   MessageBoxW(w,tr(Text::StartupRestoreFailed),appCaption(Text::SaveFailed).c_str(),MB_OK|MB_ICONWARNING);
  return false;
 }
 if(cfg.work!=before.work||cfg.preview!=before.preview)cancelPreview();
 if(cfg.work!=before.work)resetWork();
 if(!cfg.missedNotice&&noticeKind==NoticeKind::Missed)destroyToast();
 if(cfg.autoCheckUpdates!=before.autoCheckUpdates)scheduleUpdateCheck();
 refreshWorkTimer();
 saveFeedbackUntil=now()+saveFeedbackMs;
 if(SetTimer(w,saveFeedbackTimer,UINT(saveFeedbackMs),nullptr))
  SetDlgItemTextW(w,IDOK,tr(Text::Saved));
 savedStartup=startupChanged?startupEnabled:startupWasEnabled;
 offerStartupSwitch=!savedStartup&&!startupChanged&&!previousStartup.empty();
 SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,savedStartup?BST_CHECKED:BST_UNCHECKED,0);
 showStartupChildren();
 layoutSettings(w,true);
 updateSettingsCaption(w);
 return true;
}

void closeSettings(HWND w) {
 if(settingsChanged()&&!testMode) {
  int choice=MessageBoxW(w,tr(Text::SaveBeforeClosing),appCaption(Text::Settings).c_str(),
   MB_YESNOCANCEL|MB_ICONQUESTION);
  if(choice==IDYES) {
   if(!saveSettings(w))return;
  } else if(choice!=IDNO)return;
 }
 DestroyWindow(w);
}

TestFlow chooseFullscreenTest(HWND w) {
 if(testMode)return TestFlow::FullscreenResume;
 HMENU menu=CreatePopupMenu();
 if(!menu)return TestFlow::None;
 AppendMenuW(menu,MF_STRING,1,tr(Text::TestExitFullscreen));
 AppendMenuW(menu,MF_STRING,2,tr(Text::TestFullscreenLimit));
 RECT anchor{};
 GetWindowRect(GetDlgItem(w,fullscreenFlowTestId),&anchor);
 UINT choice=TrackPopupMenu(menu,TPM_NONOTIFY|TPM_RETURNCMD,anchor.left,anchor.bottom,0,w,nullptr);
 DestroyMenu(menu);
 return choice==1?TestFlow::FullscreenResume:choice==2?TestFlow::FullscreenTimeout:TestFlow::None;
}

void applyTestLanguage(HWND w,bool create) {
 SetWindowTextW(w,tr(Text::TestsTitle));
 for(const auto& button:testButtons) {
  SetDlgItemTextW(w,button.id,tr(button.label));
  setTooltip(testTip,w,button.id,button.help,create);
 }
 SetDlgItemTextW(w,testPreviewHeading,tr(Text::PreviewTests));
 SetDlgItemTextW(w,testFlowHeading,tr(Text::FlowTests));
 SetDlgItemTextW(w,testHintId,tr(Text::TestPageHint));
 SetDlgItemTextW(w,backFromTestsId,tr(Text::CloseTests));
}

void updateTestFont(HWND w) {
 HFONT replacement=font(w,settingsFontSize());
 HFONT headings=font(w,settingsFontSize()+3,FW_SEMIBOLD);
 EnumChildWindows(w,[](HWND child,LPARAM value)->BOOL {
  SendMessageW(child,WM_SETFONT,static_cast<WPARAM>(value),FALSE);
  return TRUE;
 },reinterpret_cast<LPARAM>(replacement));
 for(int id:{testPreviewHeading,testFlowHeading})
  SendDlgItemMessageW(w,id,WM_SETFONT,reinterpret_cast<WPARAM>(headings),FALSE);
 if(testFont)DeleteObject(testFont);
 if(testHeadingFont)DeleteObject(testHeadingFont);
 testFont=replacement;
 testHeadingFont=headings;
}

LRESULT CALLBACK TestWindowProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE:
  for(const auto& button:testButtons)control(w,L"BUTTON",nullptr,BS_MULTILINE|WS_TABSTOP,button.id);
  for(int id:{testPreviewHeading,testFlowHeading,testHintId})control(w,L"STATIC",nullptr,SS_NOPREFIX,id);
  control(w,L"BUTTON",nullptr,WS_TABSTOP,backFromTestsId);
  testTip=createTooltips(w);
  applyTestLanguage(w,true);
  updateTestFont(w);
  return 0;
 case WM_SIZE:
  if(wp!=SIZE_MINIMIZED)layoutTestPage(w);
  return 0;
 case WM_GETMINMAXINFO: {
  auto* limits=reinterpret_cast<MINMAXINFO*>(lp);
  MONITORINFO monitor{sizeof(monitor)};
  if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&monitor)) {
   RECT frame=frameForClient(testWindowStyle,settingsExStyle,dpiOf(w),testMinWidth,0);
   frame.bottom+=std::min(scale(w,settingsDefaultHeight),
    testPageHeight(w,testFont?testFont:settingsFont,testHeadingFont?testHeadingFont:settingsHeadingFont));
   limits->ptMinTrackSize.x=std::min(int(frame.right-frame.left),int(monitor.rcWork.right-monitor.rcWork.left));
   limits->ptMinTrackSize.y=std::min(int(frame.bottom-frame.top),int(monitor.rcWork.bottom-monitor.rcWork.top));
  }
  return 0;
 }
 case WM_DPICHANGED: {
  const auto* rect=reinterpret_cast<const RECT*>(lp);
  SetWindowPos(w,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,
   SWP_NOACTIVATE|SWP_NOZORDER);
  updateTestFont(w);
  layoutTestPage(w);
  return 0;
 }
 case WM_FONTCHANGE:
 case WM_SETTINGCHANGE:
  readSystemFont();
  updateTestFont(w);
  layoutTestPage(w);
  return 0;
 case WM_COMMAND:
  if(LOWORD(wp)==backFromTestsId||LOWORD(wp)==IDCANCEL) {
   DestroyWindow(w);
   return 0;
  }
  if(LOWORD(wp)==flowTestId||LOWORD(wp)==fullscreenFlowTestId||LOWORD(wp)==idleFlowTestId) {
   if(HIWORD(wp)==BN_CLICKED&&isWorking()&&!idleLatched) {
    bool idleTest=LOWORD(wp)==idleFlowTestId;
    Config draft=cfg;
    if(readSettingsDraft(settings,idleTest?SettingsInput::IdleTest:SettingsInput::Save,draft)) {
     TestFlow scenario=idleTest?TestFlow::IdleActive:LOWORD(wp)==flowTestId?TestFlow::Preview:chooseFullscreenTest(w);
     if(scenario!=TestFlow::None)startTestFlow(scenario,draft);
    }
   }
   return 0;
  }
  if(LOWORD(wp)==maskTestId||LOWORD(wp)==toastTestId||
   LOWORD(wp)==fullscreenTestId||LOWORD(wp)==missedTestId) {
   if(HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)!=maskTestId||isWorking())) {
    int id=LOWORD(wp);
    bool maskTest=id==maskTestId;
    SettingsInput use=maskTest?SettingsInput::MaskTest:id==missedTestId?SettingsInput::MissedTest:
     id==fullscreenTestId?SettingsInput::DeferredTest:SettingsInput::NoticeTest;
    Config draft=cfg;
    if(readSettingsDraft(settings,use,draft)) {
     cancelTestFlow();
     if(maskTest)startRest(RestKind::Test,draft);
     else showToast(id==missedTestId?NoticeKind::MissedTest:
      id==fullscreenTestId?NoticeKind::DeferredTest:NoticeKind::Test,draft);
    }
   }
   return 0;
  }
  break;
 case WM_DESTROY:
  if(testTip)DestroyWindow(testTip);
  testTip=nullptr;
  testWindow=nullptr;
  requestInstallRetry();
  if(testFlow!=TestFlow::ActiveMask)cancelTestFlow();
  if(testFont){DeleteObject(testFont);testFont=nullptr;}
  if(testHeadingFont){DeleteObject(testHeadingFont);testHeadingFont=nullptr;}
  return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}

void showTestWindow(HWND owner) {
 if(testWindow) {
  SetForegroundWindow(testWindow);
  return;
 }
 RECT anchor{};
 GetWindowRect(owner,&anchor);
 MONITORINFO monitor{sizeof(monitor)};
 if(!GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor))return;
 const RECT& area=monitor.rcWork;
 RECT frame=frameForClient(testWindowStyle,settingsExStyle,dpiOf(owner),settingsDefaultWidth,0);
 frame.bottom+=std::min(scale(owner,settingsDefaultHeight),testPageHeight(owner,settingsFont,settingsHeadingFont));
 int width=std::min(int(frame.right-frame.left),int(area.right-area.left));
 int height=std::min(int(frame.bottom-frame.top),int(area.bottom-area.top));
 int gap=scale(owner,10);
 int x=anchor.right+gap;
 if(x+width>area.right) {
  x=anchor.left-gap-width;
  if(x<area.left)x=anchor.left+scale(owner,36);
 }
 x=std::clamp(x,int(area.left),int(area.right)-width);
 int y=std::clamp(int(anchor.top),int(area.top),int(area.bottom)-height);
 testWindow=CreateWindowExW(settingsExStyle,L"EyeRest.Tests",tr(Text::TestsTitle),testWindowStyle,
  x,y,width,height,owner,nullptr,instance,nullptr);
 if(!testWindow)return;
 updateWindowIcon(testWindow);
 layoutTestPage(testWindow);
 if(!testMode) {
  ShowWindow(testWindow,SW_SHOW);
  SetForegroundWindow(testWindow);
 }
}

LRESULT CALLBACK SettingsProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE: {
  settingsScroll=0;
  settingsAdvanced=false;
  saveFeedbackUntil=0;
  control(w,L"BUTTON",nullptr,BS_AUTOCHECKBOX|BS_PUSHLIKE|WS_TABSTOP,advancedId);
  settingsList=CreateWindowExW(WS_EX_CONTROLPARENT,L"EyeRest.SettingsList",nullptr,
   WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,0,0,w,
   reinterpret_cast<HMENU>(INT_PTR(settingsListId)),instance,nullptr);
  if(!settingsList)return -1;
  auto addField=[&](int index,bool visible) {
   const Field& f=fields[index];
   control(settingsList,L"STATIC",nullptr,SS_NOPREFIX|SS_NOTIFY,301+index,visible);
   HWND edit=control(settingsList,L"EDIT",std::to_wstring(cfg.*f.member/f.unit).c_str(),
    WS_TABSTOP|ES_AUTOHSCROLL|ES_NUMBER,f.id,visible);
   LONG_PTR original=SetWindowLongPtrW(edit,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(IntegerEditProc));
   if(original)editProc=reinterpret_cast<WNDPROC>(original);
  };
  auto checkbox=[&](int id,bool checked,DWORD style=0,bool visible=true) {
   HWND button=control(settingsList,L"BUTTON",nullptr,BS_AUTOCHECKBOX|BS_LEFTTEXT|BS_LEFT|BS_NOTIFY|WS_TABSTOP|style,id,visible);
   SendMessageW(button,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);
  };
  for(const SettingsGroup& group:settingsGroups) {
   control(settingsList,L"STATIC",nullptr,SS_NOPREFIX,group.id,!group.advanced);
   for(int i=0;i<fieldCount;++i) {
    const Field& f=fields[i];
    if(f.group==group.group&&i!=maxDelayIndex) {
     addField(i,!f.advanced);
     if(i==idleIndex)checkbox(fullscreenIdleId,cfg.fullscreenIdleExempt,BS_MULTILINE,false);
    }
   }
   if(group.group==FieldGroup::Rest) {
    checkbox(fullscreenId,cfg.fullscreen,BS_MULTILINE);
    addField(maxDelayIndex,cfg.fullscreen);
    checkbox(missedNoticeId,cfg.missedNotice,BS_MULTILINE);
   }
  }
  control(settingsList,L"STATIC",nullptr,SS_NOPREFIX|SS_NOTIFY,languageLabelId);
  HWND combo=control(settingsList,L"COMBOBOX",nullptr,CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,languageId);
  if(!combo)return -1;
  languageComboProc=reinterpret_cast<WNDPROC>(
   SetWindowLongPtrW(combo,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(LanguageComboProc)));
  if(!languageComboProc)return -1;
  for(Language language:languages) {
   LRESULT row=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(languageName(language)));
   if(row<0)return -1;
   SendMessageW(combo,CB_SETITEMDATA,WPARAM(row),LPARAM(language));
   if(language==cfg.language)SendMessageW(combo,CB_SETCURSEL,WPARAM(row),0);
  }
  std::wstring startupTarget=readStartupTarget();
  savedStartup=startupTargetsThisCopy(startupTarget);
  offerStartupSwitch=!savedStartup&&!startupTarget.empty();
  checkbox(startupId,savedStartup);
  checkbox(loginNoticeId,cfg.loginNotice,BS_MULTILINE,savedStartup);
  control(settingsList,L"BUTTON",nullptr,BS_MULTILINE|BS_NOTIFY|WS_TABSTOP,switchStartupId,savedStartup&&offerStartupSwitch);
  control(settingsList,L"STATIC",nullptr,SS_NOPREFIX,versionId);
  control(settingsList,L"BUTTON",nullptr,BS_MULTILINE|BS_NOTIFY|WS_TABSTOP,checkUpdateId);
  checkbox(autoUpdateId,cfg.autoCheckUpdates,BS_MULTILINE);
  control(w,L"BUTTON",nullptr,WS_TABSTOP,openTestsId);
  control(w,L"BUTTON",nullptr,BS_MULTILINE|WS_TABSTOP,defaultsId);
  control(w,L"BUTTON",nullptr,BS_DEFPUSHBUTTON|WS_TABSTOP,IDOK);
  settingsTip=createTooltips(w);
  updateSettingsTips(w,true);
  applySettingsLanguage(w);
  updateSettingsCaption(w);
  updateSettingsFont(w);
  layoutSettings(w);
  return 0;
 }
 case WM_SIZE:
  if(wp!=SIZE_MINIMIZED)layoutSettings(w);
  return 0;
 case WM_SYSCOLORCHANGE:
  RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN);
  break;
 case WM_EXITSIZEMOVE:layoutSettings(w);return 0;
 case WM_MOUSEWHEEL:return SendMessageW(settingsList,msg,wp,lp);
 case WM_TIMER: {
  if(wp!=saveFeedbackTimer)break;
  ULONGLONG t=now();
  if(t<saveFeedbackUntil)SetTimer(w,saveFeedbackTimer,UINT(saveFeedbackUntil-t),nullptr);
  else {
   KillTimer(w,saveFeedbackTimer);
   SetDlgItemTextW(w,IDOK,tr(Text::SaveSettings));
  }
  return 0;
 }
 case WM_SETTINGCHANGE:
 case WM_FONTCHANGE:
  readSystemFont();
  updateSettingsFont(w);
  layoutSettings(w);
  return 0;
 case WM_DISPLAYCHANGE: {
  RECT frame{};
  GetWindowRect(w,&frame);
  fitSettings(w,MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),dpiOf(w),&frame);
  return 0;
 }
 case WM_GETMINMAXINFO: {
  auto* limits=reinterpret_cast<MINMAXINFO*>(lp);
  MONITORINFO mi{sizeof(mi)};
  if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi)) {
   limits->ptMinTrackSize.x=std::min(scale(w,300),int(mi.rcWork.right-mi.rcWork.left));
   limits->ptMinTrackSize.y=std::min(scale(w,310+5*(settingsFontSize()-14)),int(mi.rcWork.bottom-mi.rcWork.top));
  }
  return 0;
 }
 case WM_SYSCOMMAND:
  if((wp&0xfff0)==SC_MAXIMIZE)return 0;
  break;
 case WM_COMMAND:
  if(LOWORD(wp)==checkUpdateId&&HIWORD(wp)==BN_CLICKED) {
   beginUpdateCheck(true);
   return 0;
  }
  if(LOWORD(wp)==openTestsId&&HIWORD(wp)==BN_CLICKED) {
   showTestWindow(w);
   return 0;
  }
  if(LOWORD(wp)==advancedId&&HIWORD(wp)==BN_CLICKED) {
   setAdvancedSettings(w,SendDlgItemMessageW(w,advancedId,BM_GETCHECK,0,0)==BST_CHECKED);
   return 0;
  }
  if(LOWORD(wp)==defaultsId&&HIWORD(wp)==BN_CLICKED) {
   fillSettingsDefaults(w);
   return 0;
  }
  if(LOWORD(wp)==switchStartupId&&HIWORD(wp)==BN_CLICKED) {
   if(!settingsChecked(startupId))return 0;
   if(writeStartupTarget(executablePath)) {
    savedStartup=true;
    offerStartupSwitch=false;
    SendDlgItemMessageW(settingsList,startupId,BM_SETCHECK,BST_CHECKED,0);
    SetFocus(GetDlgItem(settingsList,startupId));
    showStartupChildren();
    layoutSettings(w,true);
    updateSettingsCaption(w);
   } else if(!testMode) {
    MessageBoxW(w,tr(Text::StartupWriteFailed),appCaption(Text::SaveFailed).c_str(),MB_OK|MB_ICONWARNING);
   }
   return 0;
  }
  if(LOWORD(wp)==IDOK){saveSettings(w);return 0;}
  if(LOWORD(wp)==IDCANCEL){closeSettings(w);return 0;}
  break;
 case WM_DPICHANGED: {
  const auto* proposed=reinterpret_cast<const RECT*>(lp);
  fitSettings(w,MonitorFromRect(proposed,MONITOR_DEFAULTTONEAREST),HIWORD(wp),proposed);
  updateSettingsFont(w);
  layoutSettings(w);
  return 0;
 }
 case WM_CLOSE:closeSettings(w);return 0;
 case WM_DESTROY:
  if(testWindow)DestroyWindow(testWindow);
  if(settingsTip)DestroyWindow(settingsTip);
  settingsTip=nullptr;
  settings=nullptr;
  requestInstallRetry();
  cancelTestFlow();
  settingsList=nullptr;
  if(settingsFont){DeleteObject(settingsFont);settingsFont=nullptr;}
  if(settingsHeadingFont){DeleteObject(settingsHeadingFont);settingsHeadingFont=nullptr;}
  return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}

HWND createSettingsWindow() {
 POINT cursor{};
 GetCursorPos(&cursor);
 HMONITOR monitor=MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);
 HWND w=CreateWindowExW(settingsExStyle,L"EyeRest.Settings",appCaption(Text::Settings).c_str(),
  settingsStyle,cursor.x,cursor.y,1,1,nullptr,nullptr,instance,nullptr);
 if(w) {
  fitSettings(w,monitor,dpiOf(w));
  updateWindowIcon(w);
 }
 return w;
}

void openSettings() {
 if(settings) {
  if(IsIconic(settings))ShowWindow(settings,SW_RESTORE);
  SetForegroundWindow(settings);
  return;
 }
 settings=createSettingsWindow();
 if(!settings)return;
 ShowWindow(settings,SW_SHOW);
 SetForegroundWindow(settings);
 HWND first=GetDlgItem(settingsList,fields[0].id);
 SetFocus(first);
 SendMessageW(first,EM_SETSEL,0,-1);
}
enum TrayCommand { restNow=10, openOptions, quit, viewHistory, pauseReminders };

constexpr int historySummaryId=501, historyListId=502, historyWarningId=503;
constexpr Text historyColumns[]={Text::HistoryStatus,Text::HistoryTime,Text::HistoryDuration};
HFONT historyFont=nullptr;

std::wstring historyTimeText(ULONGLONG timestamp) {
 if(!timestamp)return L"—";
 FILETIME fileTime{DWORD(timestamp),DWORD(timestamp>>32)};
 SYSTEMTIME utc{}, local{};
 if(!FileTimeToSystemTime(&fileTime,&utc)||!SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local))return L"—";
 wchar_t text[32]{};
 swprintf(text,32,L"%04u-%02u-%02u %02u:%02u:%02u",unsigned(local.wYear),unsigned(local.wMonth),
  unsigned(local.wDay),unsigned(local.wHour),unsigned(local.wMinute),unsigned(local.wSecond));
 return text;
}

void layoutHistory(HWND w) {
 RECT client{};
 GetClientRect(w,&client);
 int margin=scale(w,12), line=scale(w,settingsFontSize()+10);
 int width=std::max(1,int(client.right)-2*margin);
 int warningHeight=historyDirty?line*2+margin:0;
 MoveWindow(GetDlgItem(w,historySummaryId),margin,margin,width,line,TRUE);
 HWND list=GetDlgItem(w,historyListId);
 MoveWindow(list,margin,margin+line,width,std::max(1,int(client.bottom)-2*margin-line-warningHeight),TRUE);
 HWND warning=GetDlgItem(w,historyWarningId);
 if(historyDirty)MoveWindow(warning,margin,client.bottom-margin-warningHeight+scale(w,6),width,line*2,TRUE);
 ShowWindow(warning,historyDirty?SW_SHOWNA:SW_HIDE);

 RECT table{};
 GetClientRect(list,&table);
 int statusWidth=scale(w,std::max(86,6*settingsFontSize()));
 int timeWidth=scale(w,std::max(186,12*settingsFontSize()));
 ListView_SetColumnWidth(list,0,statusWidth);
 ListView_SetColumnWidth(list,1,timeWidth);
 ListView_SetColumnWidth(list,2,std::max(scale(w,110),int(table.right)-statusWidth-timeWidth-2));
}

void refreshHistoryWindow() {
 if(!historyWindow)return;
 SetWindowTextW(historyWindow,tr(Text::HistoryTitle));
 SetDlgItemTextW(historyWindow,historySummaryId,healthText().c_str());
 SetDlgItemTextW(historyWindow,historyWarningId,tr(Text::HistoryWriteFailed));
 HWND list=GetDlgItem(historyWindow,historyListId);
 SendMessageW(list,WM_SETREDRAW,FALSE,0);
 ListView_DeleteAllItems(list);
 for(int i=0;i<int(std::size(historyColumns));++i) {
  LVCOLUMNW column{};
  column.mask=LVCF_TEXT;
  column.pszText=const_cast<wchar_t*>(tr(historyColumns[i]));
  SendMessageW(list,LVM_SETCOLUMNW,WPARAM(i),reinterpret_cast<LPARAM>(&column));
 }
 int i=0;
 for(auto it=breakHistory.rbegin();it!=breakHistory.rend();++it) {
  const BreakRecord& record=*it;
  LVITEMW item{};
  item.mask=LVIF_TEXT;
  item.iItem=i++;
  item.pszText=const_cast<wchar_t*>(tr(record.completed?Text::HistoryCompleted:Text::HistoryMissed));
  LRESULT row=SendMessageW(list,LVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&item));
  if(row<0)continue;
  std::wstring time=historyTimeText(record.timestamp);
  item.iSubItem=1;
  item.pszText=time.data();
  SendMessageW(list,LVM_SETITEMTEXTW,WPARAM(row),reinterpret_cast<LPARAM>(&item));
  if(record.completed) {
   std::wstring duration=record.timestamp?durationText(record.duration,cfg.language):L"—";
   item.iSubItem=2;
   item.pszText=duration.data();
   SendMessageW(list,LVM_SETITEMTEXTW,WPARAM(row),reinterpret_cast<LPARAM>(&item));
  }
 }
 SendMessageW(list,WM_SETREDRAW,TRUE,0);
 layoutHistory(historyWindow);
 InvalidateRect(list,nullptr,TRUE);
}

void updateHistoryFont(HWND w) {
 HFONT replacement=font(w,settingsFontSize());
 for(int id:{historySummaryId,historyListId,historyWarningId})
  SendDlgItemMessageW(w,id,WM_SETFONT,reinterpret_cast<WPARAM>(replacement),FALSE);
 if(historyFont)DeleteObject(historyFont);
 historyFont=replacement;
}

LRESULT CALLBACK HistoryProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE: {
  control(w,L"STATIC",nullptr,SS_NOPREFIX,historySummaryId);
  control(w,L"STATIC",nullptr,SS_NOPREFIX,historyWarningId,false);
  HWND list=CreateWindowExW(WS_EX_CLIENTEDGE,WC_LISTVIEWW,nullptr,
   WS_CHILD|WS_VISIBLE|WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_NOSORTHEADER,
   0,0,0,0,w,reinterpret_cast<HMENU>(INT_PTR(historyListId)),instance,nullptr);
  if(!list)return -1;
  ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
  for(int i=0;i<int(std::size(historyColumns));++i) {
   LVCOLUMNW column{};
   column.mask=LVCF_WIDTH|LVCF_TEXT|LVCF_SUBITEM;
   column.cx=scale(w,120);
   column.pszText=const_cast<wchar_t*>(tr(historyColumns[i]));
   column.iSubItem=i;
   if(SendMessageW(list,LVM_INSERTCOLUMNW,WPARAM(i),reinterpret_cast<LPARAM>(&column))<0)return -1;
  }
  updateHistoryFont(w);
  return 0;
 }
 case WM_SIZE:
  if(wp!=SIZE_MINIMIZED)layoutHistory(w);
  return 0;
 case WM_SETFOCUS:
  SetFocus(GetDlgItem(w,historyListId));
  return 0;
 case WM_NOTIFY: {
  const auto* header=reinterpret_cast<const NMHDR*>(lp);
  if(header&&header->idFrom==historyListId&&header->code==LVN_KEYDOWN&&
   reinterpret_cast<const NMLVKEYDOWN*>(lp)->wVKey==VK_ESCAPE) {
   PostMessageW(w,WM_CLOSE,0,0);
   return 0;
  }
  break;
 }
 case WM_DPICHANGED: {
  const auto* bounds=reinterpret_cast<const RECT*>(lp);
  SetWindowPos(w,nullptr,bounds->left,bounds->top,bounds->right-bounds->left,bounds->bottom-bounds->top,
   SWP_NOZORDER|SWP_NOACTIVATE);
  updateHistoryFont(w);
  layoutHistory(w);
  return 0;
 }
 case WM_SETTINGCHANGE:
 case WM_FONTCHANGE:
  readSystemFont();
  updateHistoryFont(w);
  refreshHistoryWindow();
  return 0;
 case WM_DESTROY:
  historyWindow=nullptr;
  if(historyFont){DeleteObject(historyFont);historyFont=nullptr;}
  return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}

void showBreakHistory() {
 if(historyWindow) {
  SetForegroundWindow(historyWindow);
  return;
 }
 INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES};
 if(!InitCommonControlsEx(&controls))return;
 POINT cursor{};
 GetCursorPos(&cursor);
 MONITORINFO info{sizeof(info)};
 if(!GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&info))return;
 historyWindow=CreateWindowExW(0,L"EyeRest.History",tr(Text::HistoryTitle),settingsStyle|WS_CAPTION,
  cursor.x,cursor.y,1,1,nullptr,nullptr,instance,nullptr);
 if(!historyWindow)return;
 HWND w=historyWindow;
 const RECT& area=info.rcWork;
 int width=std::min(scale(w,540),int(area.right-area.left));
 int height=std::min(scale(w,475),int(area.bottom-area.top));
 SetWindowPos(w,nullptr,area.left+(area.right-area.left-width)/2,area.top+(area.bottom-area.top-height)/2,
  width,height,SWP_NOZORDER|SWP_NOACTIVATE);
 updateWindowIcon(w);
 refreshHistoryWindow();
 if(!testMode) {
  ShowWindow(w,SW_SHOW);
  SetForegroundWindow(w);
 }
}

void toggleUserPause(ULONGLONG t=now()) {
 if(pauseStarted) {
  ULONGLONG pausedFor=t-pauseStarted;
  if(scheduledRestAt)scheduledRestAt+=pausedFor;
  if(previewRestAt)previewRestAt+=pausedFor;
  if(fullscreenDeferredAt)fullscreenDeferredAt+=pausedFor;
  pauseStarted=0;
  lastActivityAt=t;
  if(idleLatched)resetWork(t);
  beginEyeUse(t);
  refreshWorkTimer();
 } else {
  endEyeUse(t);
  pauseStarted=t;
  setActivityInput(false);
  cancelTestFlow();
  if(!isWorking())finishRest();
  destroyToast();
  stopFullscreenWatch();
  KillTimer(host,HEARTBEAT);
 }
 updateWindowIcon(host);
 updateWindowIcon(settings);
 updateWindowIcon(testWindow);
 updateWindowIcon(historyWindow);
 requestInstallRetry();
 trayTip(true,true);
}

void runTrayCommand(UINT command) {
 if(command==pauseReminders)toggleUserPause();
 else if(command==restNow&&isWorking()&&!pauseStarted)startRest(RestKind::Manual);
 else if(command==openOptions)openSettings();
 else if(command==viewHistory)showBreakHistory();
 else if(command==quit)DestroyWindow(host);
}

HMENU createTrayMenu() {
 HMENU menu=CreatePopupMenu();
 if(!menu)return nullptr;
 trayTip();
 AppendMenuW(menu,MF_STRING|MF_GRAYED,0,trayStatus.c_str());
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,pauseReminders,tr(pauseStarted?Text::ResumeReminders:Text::PauseReminders));
 UINT restAction=MF_STRING|(isWorking()&&!pauseStarted?MF_ENABLED:MF_GRAYED);
 AppendMenuW(menu,restAction,restNow,tr(Text::BreakNow));
 AppendMenuW(menu,MF_STRING,openOptions,tr(Text::SettingsMenu));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,viewHistory,(healthText()+L"...").c_str());
 if(historyDirty)AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(Text::HistoryUnsaved));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,quit,tr(Text::Quit));
 return menu;
}

void trayMenu() {
 static bool menuOpen=false;
 if(menuOpen)return;
 HMENU menu=createTrayMenu();
 if(!menu)return;
 POINT cursor{};
 GetCursorPos(&cursor);
 HWND previousForeground=GetForegroundWindow();
 menuOpen=true;
 SetForegroundWindow(host);
 UINT command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,cursor.x,cursor.y,0,host,nullptr);
 menuOpen=false;
 DestroyMenu(menu);
 PostMessageW(host,WM_NULL,0,0);
 if(!command&&GetForegroundWindow()==host&&isMask(previousForeground)) {
  SetForegroundWindow(previousForeground);
  SetFocus(previousForeground);
 }
 runTrayCommand(command);
}

void stopReminder() {
 cancelTestFlow();
 stopFullscreenWatch();
 if(!masks.empty())finishRest();
 destroyToast();
 phase=Phase::Work;
}

void refreshDisplays() {
 if(isWorking())refreshWorkTimer();
 else if(!masks.empty()) {
  bool hadFocus=isMask(GetForegroundWindow());
  clearMasks();
  EnumDisplayMonitors(nullptr,nullptr,createMask,0);
  if(masks.empty())finishRest();
  else {
   if(hadFocus)focusMaskAtCursor();
   if(phase!=Phase::FadeOut)updateRestClock(now());
  }
 }
 if(toast) {
  MONITORINFO info{sizeof(info)};
  if(GetMonitorInfoW(MonitorFromWindow(toast,MONITOR_DEFAULTTONEAREST),&info)) {
   const RECT& area=info.rcWork;
   // Move onto the destination before measuring its DPI.
   RECT bounds{};
   if(!GetWindowRect(toast,&bounds)||!PtInRect(&area,POINT{bounds.left,bounds.top}))
    SetWindowPos(toast,HWND_TOPMOST,area.left,area.top,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
   positionToast(area);
   if(!drawToastText())destroyToast();
   else raiseToast();
  }
 }
 trayTip();
}

void refreshSession() {
 ULONGLONG t=now();
 if(sessionUnavailable()) {
  if(!sessionAwayTick) {
   sessionAwayTick=GetTickCount64();
   sessionAwayClock=t;
   endEyeUse(t);
   setActivityInput(false);
   stopReminder();
   KillTimer(host,HEARTBEAT);
  }
 } else if(sessionAwayTick) {
  if(sessionUnlocked)resumeSession(t,GetTickCount64());
  refreshWorkTimer();
 } else if(!scheduledRestAt) {
  lastActivityAt=t;
  resetWork(t);
  beginEyeUse(t);
  refreshWorkTimer();
 }
 trayTip();
}

void handleActivity(bool key,const POINT* cursor) {
 if(testFlow==TestFlow::IdleActive&&(key||(cursor&&testPointer.passedDistance(*cursor,flowConfig.mouse))))
  finishIdleTest();
 if(pauseStarted||sessionUnavailable())return;
 if(!key&&(!cursor||!workPointer.passedDistance(*cursor,cfg.mouse)))return;
 if(cursor)workPointer.reset(*cursor);
 ULONGLONG t=now();
 if(sessionAwayTick) {
  resumeSession(t,GetTickCount64());
  refreshWorkTimer();
  trayTip();
  return;
 }
 // Input can be delivered before the timer that would latch inactivity.
 ULONGLONG idle=t-std::min(t,lastActivityAt);
 bool expired=false;
 if(!idleLatched&&isWorking()&&lastActivityAt&&idle>=idleLimitMs()) {
  auto limit=workIdleLimit(t,idle,GetForegroundWindow());
  expired=idle>=limit;
 }
 lastActivityAt=t;
 fullscreenIdleActive=false;
 if(!idleLatched&&!expired)return;
 if(expired) {
  resetEyeUse();
  cancelPreview();
  cancelTestFlow();
 }
 resetWork(t);
 beginEyeUse(t);
 refreshWorkTimer();
 trayTip();
}

void handleRawInput(LPARAM data,const POINT& point) {
 if(!armed&&!activityInputRegistered)return;
 RAWINPUT input{};
 UINT size=sizeof(input);
 if(GetRawInputData(reinterpret_cast<HRAWINPUT>(data),RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER))==UINT(-1))
  return;
 if(activityInputRegistered) {
  if(input.header.dwType==RIM_TYPEKEYBOARD&&!(input.data.keyboard.Flags&RI_KEY_BREAK))
   handleActivity(true,nullptr);
  else if(input.header.dwType==RIM_TYPEMOUSE) {
   const RAWMOUSE& mouse=input.data.mouse;
   if(mouse.lLastX||mouse.lLastY||(mouse.usFlags&MOUSE_MOVE_ABSOLUTE))
    handleActivity(false,&point);
  }
  return;
 }
 if(input.header.dwType==RIM_TYPEKEYBOARD) {
  UINT key=input.data.keyboard.VKey;
  if(key<256) {
   bool released=(input.data.keyboard.Flags&RI_KEY_BREAK)!=0;
   bool firstPress=!released&&!down[key];
   down[key]=!released;
   if(firstPress)beginExit(now());
  }
 } else if(input.header.dwType==RIM_TYPEMOUSE&&passedMouseDistance(origin,point,maskOptions().mouse,inputDpi)) {
  beginExit(now());
 }
}

LRESULT CALLBACK HostProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 static UINT taskbar=RegisterWindowMessageW(L"TaskbarCreated");
 if(msg==taskbar){trayIcon(w,NIM_ADD);lastTrayTip.clear();trayTip(true);return 0;}
 switch(msg) {
 case WM_INPUT: {
  // Native menus and modal dialogs dispatch input through their own message loop.
  POINT cursor{};
  if(GetCursorPos(&cursor))handleRawInput(lp,cursor);
  return DefWindowProcW(w,msg,wp,lp);
 }
 case WM_TIMER:
  if(wp==HEARTBEAT)heartbeat();
  else if(wp==ANIMATE&&!animationPending)dispatchAnimations(true);
  else if(wp==TEST_FLOW)advanceTestFlow();
  else if(wp==AUTO_UPDATE)scheduleUpdateCheck(true);
  else if(wp==APPLY_UPDATE)tryInstallUpdate();
  else if(wp==UPDATE_CLEANUP) {
   updates::discardStage(cleanupStage);
   if(GetFileAttributesW(cleanupStage.c_str())==INVALID_FILE_ATTRIBUTES||!--cleanupAttempts) {
    KillTimer(w,UPDATE_CLEANUP);
    cleanupStage.clear();
   }
  }
#ifdef EYEREST_DIAGNOSTICS
  else if(wp==BENCHMARK_END) {
   if(FILE* report=_wfopen((ini+L".wake-count").c_str(),L"w")) {
    fprintf(report,"%u\n",heartbeatCount);
    fclose(report);
   }
   DestroyWindow(w);
  }
#endif
  return 0;
 case TRAY:
  if(lp==WM_RBUTTONUP||lp==WM_CONTEXTMENU)trayMenu();
  return 0;
 case UPDATE_RESULT:
  if(updateCheckInProgress&&releaseReady.exchange(false,std::memory_order_acquire))showUpdateResult(checkedRelease);
  return 0;
 case UPDATE_DOWNLOADED:
  if(downloadingUpdate&&!updateStage.empty()) {
   downloadingUpdate=false;
   auto result=static_cast<updates::Download>(wp);
   if(result==updates::Download::Ready) {
    updateCheckButton();
    tryInstallUpdate();
   } else abandonUpdate(result==updates::Download::MissingAssets?Text::UpdateFilesMissing:Text::InstallUpdateFailed);
  }
  return 0;
 case CHECK_FULLSCREEN:
  fullscreenCheckQueued=false;
  if(watchInstallFullscreen) {
   updateFullscreenWatch();
   requestInstallRetry();
  }
  if(foregroundWatch||boundsWatch)refreshWorkTimer();
  return 0;
 case WM_WTSSESSION_CHANGE:
  if(wp==WTS_SESSION_LOCK||wp==WTS_SESSION_UNLOCK) {
   locked=wp==WTS_SESSION_LOCK;
   sessionUnlocked=!locked&&sessionAwayTick;
   refreshSession();
  }
  return 0;
 case WM_POWERBROADCAST:
  if(wp==PBT_APMSUSPEND||wp==PBT_APMRESUMEAUTOMATIC) {
   suspended=wp==PBT_APMSUSPEND;
   if(suspended)sessionUnlocked=false;
   refreshSession();
   scheduleUpdateCheck();
  } else if(wp==PBT_POWERSETTINGCHANGE&&lp) {
   const auto* setting=reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
   if(IsEqualGUID(setting->PowerSetting,sessionDisplayStatus)&&setting->DataLength==sizeof(DWORD)) {
    DWORD state=0;
    memcpy(&state,setting->Data,sizeof(state));
    bool off=state==0;
    if(off!=displayOff) {
     displayOff=off;
     refreshSession();
    }
   }
  }
  return TRUE;
 case WM_SETTINGCHANGE:
 case WM_FONTCHANGE:
  readSystemFont();
  for(Overlay& mask:masks) {
   if(mask.clockFont)DeleteObject(mask.clockFont);
   mask.clockFont=nullptr;
  }
  repaintText();
  if(toast)drawToastText();
  return 0;
 case WM_DISPLAYCHANGE:
  workPointer.monitor=testPointer.monitor=nullptr;
  workPointer.reset();
  testPointer.reset();
  refreshDisplays();
  return 0;
 case WM_TIMECHANGE:
  scheduleUpdateCheck();
  trayTip(true);
  return 0;
 case WM_DESTROY:
  if(!updateStage.empty())updates::discardStage(updateStage);
  updateStage.clear();
  cancelTestFlow();
  stopFullscreenWatch();
  setActivityInput(false);
  if(historyWindow)DestroyWindow(historyWindow);
  if(phase==Phase::Rest||phase==Phase::FadeIn)finalizeRestDuration(now());
  maskFrameAt=0;
  clearMasks();
  destroyToast();
  if(settings)DestroyWindow(settings);
  endEyeUse(now());
  if(missedBreaks)historyDirty=true;
  saveHistory();
  trayIcon(w,NIM_DELETE);
  if(displayNotification)UnregisterPowerSettingNotification(displayNotification);
  WTSUnRegisterSessionNotification(w);
  PostQuitMessage(0);
  return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
void registerClass(const wchar_t* name,WNDPROC proc,HBRUSH background=nullptr) {
 WNDCLASSEXW wc{sizeof(wc)};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=name;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=background;wc.hIcon=appIcon();RegisterClassExW(&wc);
}
#ifdef EYEREST_DIAGNOSTICS
#include "diagnostics.inc"
#endif

int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR args,int) {
 instance=h;
#ifdef EYEREST_DIAGNOSTICS
 if(wcsstr(args,L"--self-test"))return selfTest();
#endif
 wchar_t path[32768];
 DWORD pathLength=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
 if(!pathLength||pathLength>=std::size(path))return 2;
 executablePath.assign(path,pathLength);
 int argCount=0;
 auto argv=CommandLineToArgvW(GetCommandLineW(),&argCount);
 if(argv&&argCount==4&&wcscmp(argv[1],L"--apply-update")==0) {
  int result=updates::applyUpdate(executablePath,argv[2],updates::handleFromArgument(argv[3]));
  LocalFree(argv);
  return result;
 }
 HANDLE ready=nullptr;
 bool updated=false;
 updates::ResumeState resume{};
 if(argv&&argCount==5&&wcscmp(argv[1],L"--resume-update")==0&&updates::isStageFor(argv[2],executablePath)) {
  ready=updates::handleFromArgument(argv[4]);
  if(ready) {
   cleanupStage=argv[2];
   updated=wcscmp(argv[3],L"1")==0;
   updates::loadResume(cleanupStage,resume);
  }
 }
 if(argv)LocalFree(argv);
 struct ComApartment {
  HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  ~ComApartment(){if(SUCCEEDED(status))CoUninitialize();}
 } com;
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 readSystemFont();
 std::wstring directory=executablePath.substr(0,executablePath.find_last_of(L"\\/")+1);
 ini=directory+L"settings.ini";
 historyPath=directory+L"rest-history.ini";
 bool first=GetFileAttributesW(ini.c_str())==INVALID_FILE_ATTRIBUTES;
 readConfig();
 HANDLE singleton=CreateMutexW(nullptr,TRUE,L"Local\\EyeRest.Portable.v1");
 if(GetLastError()==ERROR_ALREADY_EXISTS) {
  if(singleton)CloseHandle(singleton);
  MessageBoxW(nullptr,tr(Text::AlreadyRunning),tr(Text::AppName),MB_OK);
  return 0;
 }
 readHistory();
 if(ready&&resume.savedAt&&now()>=resume.savedAt&&now()-resume.savedAt<120000) {
  scheduledRestAt=resume.restAt;
  preserveRestDeadline=scheduledRestAt!=0;
  lastActivityAt=resume.lastActivity;
  eyeUseStart=resume.eyeUseStart;
  eyeUseMs=resume.eyeUseMs;
  pauseStarted=resume.pauseStarted;
 }
 registerClass(L"EyeRest.Host",HostProc);registerClass(L"EyeRest.Mask",MaskProc);registerClass(L"EyeRest.OverlayText",DefWindowProcW);registerClass(L"EyeRest.Toast",ToastProc);registerClass(L"EyeRest.SettingsList",SettingsListProc,reinterpret_cast<HBRUSH>(COLOR_WINDOW+1));registerClass(L"EyeRest.Settings",SettingsProc,reinterpret_cast<HBRUSH>(COLOR_3DFACE+1));
 registerClass(L"EyeRest.History",HistoryProc,reinterpret_cast<HBRUSH>(COLOR_3DFACE+1));
 registerClass(L"EyeRest.Tests",TestWindowProc,reinterpret_cast<HBRUSH>(COLOR_3DFACE+1));
 host=CreateWindowExW(WS_EX_TOOLWINDOW,L"EyeRest.Host",tr(Text::AppName),WS_POPUP,0,0,0,0,nullptr,nullptr,h,nullptr);
 if(!host)return 2;
#ifdef EYEREST_DIAGNOSTICS
 if(wcsstr(args,L"--smoke-test")) {
  int result=smokeTest(h,first);
  if(singleton){ReleaseMutex(singleton);CloseHandle(singleton);}
  return result;
 }
#endif
 trayIcon(host,NIM_ADD);
 animationTimer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
  TIMER_MODIFY_STATE|SYNCHRONIZE);
 WTSRegisterSessionNotification(host,NOTIFY_FOR_THIS_SESSION);
 wchar_t* sessionInfo=nullptr;
 DWORD sessionInfoBytes=0;
 if(WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE,WTS_CURRENT_SESSION,WTSSessionInfoEx,
   &sessionInfo,&sessionInfoBytes)) {
  if(sessionInfo&&sessionInfoBytes>=sizeof(WTSINFOEXW)) {
   const auto& state=*reinterpret_cast<const WTSINFOEXW*>(sessionInfo);
   locked=state.Level==1&&state.Data.WTSInfoExLevel1.SessionFlags==WTS_SESSIONSTATE_LOCK;
  }
  WTSFreeMemory(sessionInfo);
 }
 displayNotification=RegisterPowerSettingNotification(host,&sessionDisplayStatus,DEVICE_NOTIFY_WINDOW_HANDLE);
 refreshSession();
 if(ready)refreshWorkTimer();
#ifdef EYEREST_DIAGNOSTICS
 if(wcsstr(args,L"--idle-benchmark")) {
  cfg.work=240;
  resetWork();
  SetTimer(host,BENCHMARK_END,10000,nullptr);
 } else
#endif
 {
  if(first) {
   openSettings();
   saveConfig();
  }
  if(!ready&&(wcscmp(args,L"--autostart")!=0||cfg.loginNotice))showToast(NoticeKind::Started);
 }
 saveHistory();
 if(ready&&resume.automatic)finishDailyUpdateCheck(updated);
 else scheduleUpdateCheck();
 if(ready) {
  SetEvent(ready);
  CloseHandle(ready);
  cleanupAttempts=10;
  SetTimer(host,UPDATE_CLEANUP,1000,nullptr);
 }
 MSG msg{};
 for(;;) {
  if(animationPending) {
   DWORD ready=MsgWaitForMultipleObjectsEx(1,&animationTimer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
   if(ready==WAIT_OBJECT_0) {
    animationPending=false;
    dispatchAnimations();
    continue;
   }
   if(ready!=WAIT_OBJECT_0+1)break;
   if(!PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))continue;
  } else if(GetMessageW(&msg,nullptr,0,0)<=0)break;
  if(msg.message==WM_QUIT)break;
  if(msg.message==WM_INPUT&&msg.hwnd==host) {
   handleRawInput(msg.lParam,msg.pt);
   DefWindowProcW(host,WM_INPUT,msg.wParam,msg.lParam);
   continue;
  }
  if((!settings||!IsDialogMessageW(settings,&msg))&&(!testWindow||!IsDialogMessageW(testWindow,&msg))) {
   TranslateMessage(&msg);
   DispatchMessageW(&msg);
  }
 }
 if(animationTimer)CloseHandle(animationTimer);
 if(singleton){ReleaseMutex(singleton);CloseHandle(singleton);}return 0;
}
