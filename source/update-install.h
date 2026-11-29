#pragma once

#include "update-check.h"
#include "update-public-key.h"
#include <bcrypt.h>
#include <cstring>
#include <iterator>

namespace updates {
constexpr size_t executableLimit=16*1024*1024;
constexpr size_t signatureSize=64;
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
 for(const wchar_t* file:{L"\\next.exe",L"\\next.sig",L"\\resume.bin",L"\\helper.exe"})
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

bool verifySignature(std::string_view bytes,std::string_view signature) {
 if(bytes.size()>executableLimit||signature.size()!=signatureSize)return false;
 struct Algorithm {
  BCRYPT_ALG_HANDLE value=nullptr;
  ~Algorithm(){if(value)BCryptCloseAlgorithmProvider(value,0);}
 } sha,ec;
 struct Key {
  BCRYPT_KEY_HANDLE value=nullptr;
  ~Key(){if(value)BCryptDestroyKey(value);}
 } key;
 if(BCryptOpenAlgorithmProvider(&sha.value,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0||
  BCryptOpenAlgorithmProvider(&ec.value,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0)<0)return false;
 struct PublicBlob {
  BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32};
  BYTE point[sizeof(publisherPublicKey)]{};
 } blob;
 memcpy(blob.point,publisherPublicKey,sizeof(blob.point));
 if(BCryptImportKeyPair(ec.value,nullptr,BCRYPT_ECCPUBLIC_BLOB,&key.value,
  reinterpret_cast<BYTE*>(&blob),sizeof(blob),0)<0)return false;
 BYTE digest[32]{};
 auto data=[](std::string_view text){return reinterpret_cast<BYTE*>(const_cast<char*>(text.data()));};
 return BCryptHash(sha.value,nullptr,0,data(bytes),ULONG(bytes.size()),digest,sizeof(digest))>=0&&
  BCryptVerifySignature(key.value,nullptr,digest,sizeof(digest),data(signature),ULONG(signature.size()),0)>=0;
}

enum class Download { Ready, MissingAssets, Failed };

Download downloadUpdate(const std::wstring& stage,const Version& latest) {
 const std::wstring base=L"/slslllll/ScreenInterlude/releases/download/v"+versionText(latest)+L"/ScreenInterlude-Windows-x64";
 std::string signature, executable;
 DWORD status=0;
 if(!getHttps(L"github.com",(base+L".sig").c_str(),nullptr,signatureSize,signature,status))return Download::Failed;
 if(status==404)return Download::MissingAssets;
 if(status!=200||signature.size()!=signatureSize)return Download::Failed;
 if(!getHttps(L"github.com",(base+L".exe").c_str(),nullptr,executableLimit,executable,status))return Download::Failed;
 if(status==404)return Download::MissingAssets;
 if(status!=200||!isX64Executable(executable)||!verifySignature(executable,signature))return Download::Failed;
 std::wstring candidate=stage+L"\\next.exe";
 if(!writeFile(candidate,executable.data(),DWORD(executable.size()))||fileVersion(candidate.c_str())!=latest||
  !writeFile(stage+L"\\next.sig",signature.data(),DWORD(signature.size())))return Download::Failed;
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
 std::string executable, signature;
 const bool verified=original!=Version{}&&readFile(candidate,executableLimit,executable)&&
  readFile(stage+L"next.sig",signatureSize,signature)&&isX64Executable(executable)&&
  verifySignature(executable,signature)&&fileVersion(candidate.c_str())>original;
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
