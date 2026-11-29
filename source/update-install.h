#pragma once

#include "update-check.h"
#include <bcrypt.h>
#include <cstring>
#include <iterator>

namespace updates {
constexpr size_t executableLimit=16*1024*1024;
constexpr size_t sha256Size=32;
constexpr char updateAssetName[]="ScreenInterlude-Windows-x64.exe";
constexpr wchar_t stagePrefix[]=L".screen-interlude-update-";

struct Handle {
 HANDLE value=nullptr;
 ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};

std::wstring parentDirectory(const std::wstring& path) {
 return path.substr(0,path.find_last_of(L"\\/")+1);
}

std::wstring newStage(const std::wstring& target) {
 std::wstring path=parentDirectory(target)+stagePrefix+std::to_wstring(GetCurrentProcessId())+
  L"-"+std::to_wstring(GetTickCount64());
 return CreateDirectoryW(path.c_str(),nullptr)?path:std::wstring{};
}

bool isStageFor(const std::wstring& stage,const std::wstring& target) {
 const std::wstring prefix=parentDirectory(target)+stagePrefix;
 if(stage.size()<=prefix.size()||stage.compare(0,prefix.size(),prefix)!=0)return false;
 return stage.find_first_not_of(L"0123456789-",prefix.size())==std::wstring::npos;
}

void discardStage(const std::wstring& stage) {
 if(stage.empty())return;
 for(const wchar_t* file:{L"\\next.exe",L"\\next.sha256",L"\\resume.bin",L"\\helper.exe"})
  DeleteFileW((stage+file).c_str());
 RemoveDirectoryW(stage.c_str());
}

bool readFile(const std::wstring& path,size_t limit,std::string& bytes) {
 Handle file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
 if(file.value==INVALID_HANDLE_VALUE)return false;
 LARGE_INTEGER length{};
 if(!GetFileSizeEx(file.value,&length)||length.QuadPart<=0||ULONGLONG(length.QuadPart)>limit)return false;
 bytes.resize(size_t(length.QuadPart));
 DWORD received=0;
 return ReadFile(file.value,bytes.data(),DWORD(bytes.size()),&received,nullptr)&&received==bytes.size();
}

bool writeFile(const std::wstring& path,const void* bytes,DWORD size) {
 Handle file{CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)};
 DWORD written=0;
 return file.value!=INVALID_HANDLE_VALUE&&WriteFile(file.value,bytes,size,&written,nullptr)&&written==size&&
  FlushFileBuffers(file.value);
}

bool isX64Executable(std::string_view bytes) {
 if(bytes.size()<64||bytes.substr(0,2)!="MZ")return false;
 DWORD offset=0;
 memcpy(&offset,bytes.data()+60,sizeof(offset));
 return offset<=bytes.size()-6&&bytes.substr(offset,6)==std::string_view("PE\0\0\x64\x86",6);
}

std::string sha256Bytes(std::string_view digest) {
 constexpr std::string_view prefix="sha256:";
 if(digest.size()!=prefix.size()+2*sha256Size||digest.substr(0,prefix.size())!=prefix)return {};
 digest.remove_prefix(prefix.size());
 auto nibble=[](char ch) {
  if(ch>='0'&&ch<='9')return ch-'0';
  if(ch>='a'&&ch<='f')return ch-'a'+10;
  if(ch>='A'&&ch<='F')return ch-'A'+10;
  return -1;
 };
 std::string bytes(sha256Size,'\0');
 for(size_t i=0;i<bytes.size();++i) {
  int high=nibble(digest[2*i]), low=nibble(digest[2*i+1]);
  if(high<0||low<0)return {};
  bytes[i]=char(high*16+low);
 }
 return bytes;
}

bool verifySha256(std::string_view bytes,std::string_view expected) {
 if(bytes.size()>executableLimit||expected.size()!=sha256Size)return false;
 BCRYPT_ALG_HANDLE sha=nullptr;
 if(BCryptOpenAlgorithmProvider(&sha,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
 BYTE digest[sha256Size]{};
 auto* data=reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()));
 auto status=BCryptHash(sha,nullptr,0,data,ULONG(bytes.size()),digest,sizeof(digest));
 BCryptCloseAlgorithmProvider(sha,0);
 return status>=0&&memcmp(digest,expected.data(),sizeof(digest))==0;
}

enum class Download { Ready, MissingAssets, Failed };

Download downloadUpdate(const std::wstring& stage,const Version& latest) {
 const auto version=versionText(latest);
 std::string metadata;
 DWORD status=0;
 if(!getHttps(L"api.github.com",(releaseTagPath+version).c_str(),githubJsonHeaders,
  releaseMetadataLimit,metadata,status))return Download::Failed;
 if(status==404)return Download::MissingAssets;
 Version published{};
 if(status!=200||!parseTag(releaseTag(metadata),published)||published!=latest)return Download::Failed;
 auto asset=uploadedAsset(metadata,updateAssetName);
 if(asset.empty())return Download::MissingAssets;
 const auto digest=sha256Bytes(jsonTextMember(asset,"digest"));
 if(digest.empty())return Download::Failed;
 const std::wstring path=L"/slslllll/ScreenInterlude/releases/download/v"+version+L"/"+
  std::wstring(std::begin(updateAssetName),std::end(updateAssetName)-1);
 std::string executable;
 if(!getHttps(L"github.com",path.c_str(),nullptr,executableLimit,executable,status))return Download::Failed;
 if(status==404)return Download::MissingAssets;
 if(status!=200||!isX64Executable(executable)||!verifySha256(executable,digest))return Download::Failed;
 std::wstring candidate=stage+L"\\next.exe";
 if(!writeFile(candidate,executable.data(),DWORD(executable.size()))||fileVersion(candidate.c_str())!=latest||
  !writeFile(stage+L"\\next.sha256",digest.data(),DWORD(digest.size())))return Download::Failed;
 return Download::Ready;
}

struct ResumeState {
 ULONGLONG savedAt, restAt, lastActivity, eyeUseStart, eyeUseMs, pauseStarted;
 DWORD automatic;
};

bool loadResume(const std::wstring& stage,ResumeState& value) {
 std::string bytes;
 if(!readFile(stage+L"\\resume.bin",sizeof(value),bytes)||bytes.size()!=sizeof(value))return false;
 memcpy(&value,bytes.data(),sizeof(value));
 return true;
}

HANDLE handleFromArgument(const wchar_t* argument) {
 wchar_t* end=nullptr;
 auto value=wcstoull(argument,&end,10);
 if(!value||end==argument||*end)return nullptr;
 return reinterpret_cast<HANDLE>(UINT_PTR(value));
}

bool launch(const std::wstring& path,std::wstring arguments,HANDLE inherited,Handle& process) {
 std::wstring command=L"\""+path+L"\" "+arguments+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(inherited));
 STARTUPINFOW startup{sizeof(startup)};
 PROCESS_INFORMATION child{};
 if(!CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,TRUE,0,nullptr,
  parentDirectory(path).c_str(),&startup,&child))return false;
 CloseHandle(child.hThread);
 process.value=child.hProcess;
 return true;
}

bool startInstaller(const std::wstring& target,const std::wstring& stage,const ResumeState& state) {
 const std::wstring helper=stage+L"\\helper.exe";
 if(!writeFile(stage+L"\\resume.bin",&state,sizeof(state))||!CopyFileW(target.c_str(),helper.c_str(),TRUE))return false;
 Handle parent;
 if(!DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&parent.value,SYNCHRONIZE,TRUE,0))return false;
 Handle process;
 return launch(helper,L"--apply-update \""+target.substr(parentDirectory(target).size())+L"\"",parent.value,process);
}

bool launchAfterUpdate(const std::wstring& target,const std::wstring& stage,bool installed) {
 SECURITY_ATTRIBUTES attributes{sizeof(attributes),nullptr,TRUE};
 Handle ready{CreateEventW(&attributes,TRUE,FALSE,nullptr)}, child;
 if(!ready.value||!launch(target,L"--resume-update \""+stage+L"\" "+(installed?L"1":L"0"),ready.value,child))return false;
 HANDLE wait[]{ready.value,child.value};
 if(WaitForMultipleObjects(DWORD(std::size(wait)),wait,FALSE,15000)==WAIT_OBJECT_0)return true;
 if(WaitForSingleObject(child.value,0)==WAIT_TIMEOUT) {
  TerminateProcess(child.value,2);
  WaitForSingleObject(child.value,5000);
 }
 return false;
}

int applyUpdate(const std::wstring& helper,const wchar_t* filename,HANDLE parent) {
 const std::wstring stage=parentDirectory(helper);
 if(stage.empty())return 2;
 const std::wstring work=stage.substr(0,stage.size()-1);
 const std::wstring name=filename;
 const std::wstring target=parentDirectory(work)+name;
 if(!parent||name.empty()||name.find_first_of(L"\\/:\"")!=std::wstring::npos||
  !isStageFor(work,target)||WaitForSingleObject(parent,15000)!=WAIT_OBJECT_0)return 2;
 CloseHandle(parent);

 const std::wstring candidate=stage+L"next.exe", backup=stage+L"previous.exe";
 const auto original=fileVersion(target.c_str());
 std::string executable, digest;
 const bool verified=original!=Version{}&&readFile(candidate,executableLimit,executable)&&
  readFile(stage+L"next.sha256",sha256Size,digest)&&isX64Executable(executable)&&
  verifySha256(executable,digest)&&fileVersion(candidate.c_str())>original;
 if(verified&&ReplaceFileW(target.c_str(),candidate.c_str(),backup.c_str(),0,nullptr,nullptr)&&
  launchAfterUpdate(target,work,true)) {
  DeleteFileW(backup.c_str());
  return 0;
 }
 if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES&&
  !MoveFileExW(backup.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 3;
 if(fileVersion(target.c_str())!=original)return 3;
 return launchAfterUpdate(target,work,false)?0:4;
}
}
