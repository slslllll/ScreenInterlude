#pragma once

#include <windows.h>
#include <winhttp.h>
#include <winver.h>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace updates {
using Version=std::array<WORD,4>;
constexpr wchar_t latestReleasePath[]=L"/repos/slslllll/ScreenInterlude/releases/latest";
constexpr char updateAssetName[]="ScreenInterlude-Windows-x64.exe";
constexpr wchar_t githubJsonHeaders[]=L"Accept: application/vnd.github+json";
constexpr size_t releaseMetadataLimit=1024*1024;
constexpr WORD dailyCheckHour=10;
constexpr UINT dayMs=24*60*60*1000;

SYSTEMTIME localTime() {
 SYSTEMTIME local{};
 GetLocalTime(&local);
 return local;
}

DWORD dayNumber(const SYSTEMTIME& time) {
 return DWORD(time.wYear)*10000+time.wMonth*100+time.wDay;
}

ULONGLONG ticks(FILETIME time) {
 return (ULONGLONG(time.dwHighDateTime)<<32)|time.dwLowDateTime;
}

DWORD followingDay(SYSTEMTIME local) {
 local.wHour=local.wMinute=local.wSecond=local.wMilliseconds=0;
 FILETIME date{};
 if(!SystemTimeToFileTime(&local,&date))return 0;
 ULONGLONG next=ticks(date)+ULONGLONG(dayMs)*10000;
 date={DWORD(next),DWORD(next>>32)};
 return FileTimeToSystemTime(&date,&local)?dayNumber(local):0;
}

DWORD targetDay(const SYSTEMTIME& local,DWORD nextDay,DWORD failedDay) {
 DWORD today=dayNumber(local);
 if(!nextDay)nextDay=today;
 // A failed request stays due on disk, but this process waits until tomorrow.
 return failedDay==today&&nextDay<=today?followingDay(local):nextDay;
}

bool checkDue(const SYSTEMTIME& local,DWORD scheduledDay) {
 DWORD today=dayNumber(local);
 return today>scheduledDay||(today==scheduledDay&&local.wHour>=dailyCheckHour);
}

UINT delayUntilCheck(DWORD scheduledDay) {
 SYSTEMTIME local{};
 local.wYear=WORD(scheduledDay/10000);
 local.wMonth=WORD(scheduledDay/100%100);
 local.wDay=WORD(scheduledDay%100);
 local.wHour=dailyCheckHour;
 SYSTEMTIME utc{};
 FILETIME target{}, now{};
 if(!TzSpecificLocalTimeToSystemTimeEx(nullptr,&local,&utc)||!SystemTimeToFileTime(&utc,&target))return 3600000;
 GetSystemTimeAsFileTime(&now);
 ULONGLONG end=ticks(target), start=ticks(now);
 if(end<=start)return 1;
 ULONGLONG remaining=(end-start+9999)/10000;
 return remaining>dayMs?dayMs:UINT(remaining);
}

Version fileVersion(const wchar_t* path) {
 DWORD ignored=0;
 DWORD size=GetFileVersionInfoSizeW(path,&ignored);
 if(!size)return {};
 std::vector<BYTE> buffer(size);
 if(!GetFileVersionInfoW(path,0,size,buffer.data()))return {};
 void* value=nullptr;
 UINT length=0;
 if(!VerQueryValueW(buffer.data(),L"\\",&value,&length)||length<sizeof(VS_FIXEDFILEINFO))return {};
 const auto& info=*static_cast<const VS_FIXEDFILEINFO*>(value);
 if(info.dwSignature!=0xfeef04bd)return {};
 return {HIWORD(info.dwFileVersionMS),LOWORD(info.dwFileVersionMS),
  HIWORD(info.dwFileVersionLS),LOWORD(info.dwFileVersionLS)};
}

std::wstring versionText(const Version& version) {
 std::wstring text=std::to_wstring(version[0])+L"."+std::to_wstring(version[1])+L"."+std::to_wstring(version[2]);
 if(version[3])text+=L"."+std::to_wstring(version[3]);
 return text;
}

bool parseTag(std::string_view tag,Version& version) {
 if(!tag.empty()&&(tag.front()=='v'||tag.front()=='V'))tag.remove_prefix(1);
 Version parsed{};
 for(size_t part=0;part<3;++part) {
  unsigned value=0;
  size_t digits=0;
  while(digits<tag.size()&&tag[digits]>='0'&&tag[digits]<='9') {
   value=value*10+unsigned(tag[digits]-'0');
   if(value>65535)return false;
   ++digits;
  }
  if(!digits)return false;
  parsed[part]=WORD(value);
  tag.remove_prefix(digits);
  if(part==2)break;
  if(tag.empty()||tag.front()!='.')return false;
  tag.remove_prefix(1);
 }
 if(!tag.empty())return false;
 version=parsed;
 return true;
}

constexpr std::string_view jsonWhitespace=" \t\r\n";

size_t jsonStringEnd(std::string_view json,size_t quote) {
 for(size_t pos=quote+1;pos<json.size();++pos) {
  if(json[pos]=='"')return pos+1;
  if(json[pos]=='\\')++pos;
 }
 return json.npos;
}

size_t jsonValueEnd(std::string_view json,size_t start) {
 if(start>=json.size())return json.npos;
 char first=json[start];
 if(first=='"')return jsonStringEnd(json,start);
 if(first!='{'&&first!='[') {
  size_t end=json.find_first_of(",}] \t\r\n",start);
  return end==json.npos?json.size():end;
 }
 int depth=1;
 for(size_t pos=start+1;pos<json.size();++pos) {
  char ch=json[pos];
  if(ch=='"') {
   size_t end=jsonStringEnd(json,pos);
   if(end==json.npos)return end;
   pos=end-1;
  } else if(ch=='{'||ch=='[')++depth;
  else if((ch=='}'||ch==']')&&!--depth)return pos+1;
 }
 return json.npos;
}

std::string_view jsonMember(std::string_view json,std::string_view member) {
 size_t pos=json.find_first_not_of(jsonWhitespace);
 if(pos==json.npos||json[pos]!='{')return {};
 for(;;) {
  pos=json.find_first_not_of(jsonWhitespace,pos+1);
  if(pos==json.npos||json[pos]!='"')return {};
  size_t end=jsonStringEnd(json,pos);
  if(end==json.npos)return {};
  size_t colon=json.find_first_not_of(jsonWhitespace,end);
  if(colon==json.npos||json[colon]!=':')return {};
  size_t value=json.find_first_not_of(jsonWhitespace,colon+1);
  size_t valueEnd=jsonValueEnd(json,value);
  if(valueEnd==json.npos||valueEnd==value)return {};
  if(json.substr(pos+1,end-pos-2)==member)return json.substr(value,valueEnd-value);
  pos=json.find_first_not_of(jsonWhitespace,valueEnd);
  if(pos==json.npos||json[pos]!=',')return {};
 }
}

std::string_view jsonTextMember(std::string_view json,std::string_view member) {
 auto value=jsonMember(json,member);
 return value.size()>=2&&value.front()=='"'?value.substr(1,value.size()-2):std::string_view{};
}

std::string_view releaseTag(std::string_view json) {
 return jsonTextMember(json,"tag_name");
}

std::string_view uploadedAsset(std::string_view json,std::string_view filename) {
 auto assets=jsonMember(json,"assets");
 if(assets.empty()||assets.front()!='[')return {};
 size_t pos=0;
 for(;;) {
  pos=assets.find_first_not_of(jsonWhitespace,pos+1);
  if(pos==assets.npos||assets[pos]!='{')return {};
  size_t end=jsonValueEnd(assets,pos);
  if(end==assets.npos)return {};
  auto asset=assets.substr(pos,end-pos);
  if(jsonTextMember(asset,"name")==filename&&jsonTextMember(asset,"state")=="uploaded")return asset;
  pos=assets.find_first_not_of(jsonWhitespace,end);
  if(pos==assets.npos||assets[pos]!=',')return {};
  }
}

enum class Status { Found, NoRelease, Failed };
struct Result {
 Status status=Status::Failed;
 Version version{};
 char tag[32]{};
 char digest[sizeof("sha256:")+64]{};
};

Result parseRelease(std::string_view json) {
 Result result;
 auto tag=releaseTag(json);
 if(tag.size()>=sizeof(result.tag)||!parseTag(tag,result.version))return {};
 result.status=Status::Found;
 auto asset=uploadedAsset(json,updateAssetName);
 if(!asset.empty()) {
  tag.copy(result.tag,tag.size());
  auto digest=jsonTextMember(asset,"digest");
  if(digest.size()==sizeof(result.digest)-1)digest.copy(result.digest,digest.size());
 }
 return result;
}

struct HttpHandle {
 HINTERNET value;
 ~HttpHandle(){if(value)WinHttpCloseHandle(value);}
};

bool getHttps(const wchar_t* server,const wchar_t* path,const wchar_t* headers,
 size_t limit,std::string& response,DWORD& code) {
 HttpHandle session{WinHttpOpen(L"ScreenInterlude",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
  WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
 if(!session.value||!WinHttpSetTimeouts(session.value,5000,5000,5000,5000))return false;
 HttpHandle connection{WinHttpConnect(session.value,server,INTERNET_DEFAULT_HTTPS_PORT,0)};
 if(!connection.value)return false;
 HttpHandle request{WinHttpOpenRequest(connection.value,L"GET",path,nullptr,
  WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
 if(!request.value||!WinHttpSendRequest(request.value,headers,headers?DWORD(-1):0,
  WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request.value,nullptr))return false;
 DWORD length=sizeof(code);
 if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
  WINHTTP_HEADER_NAME_BY_INDEX,&code,&length,WINHTTP_NO_HEADER_INDEX))return false;
 if(code!=200)return true;
 char buffer[8192];
 for(;;) {
  DWORD received=0;
  if(!WinHttpReadData(request.value,buffer,sizeof(buffer),&received)||response.size()+received>limit)return false;
  if(!received)return true;
  response.append(buffer,received);
 }
}

Result latestRelease() {
 DWORD code=0;
 std::string response;
 if(!getHttps(L"api.github.com",latestReleasePath,githubJsonHeaders,releaseMetadataLimit,response,code))return {};
 if(code==404)return {Status::NoRelease};
 if(code!=200)return {};
 return parseRelease(response);
}
}
