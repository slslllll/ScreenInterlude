#pragma once
#include <array>

enum class Language { English, SimplifiedChinese };
enum class Text {
#define STR(id, value) id,
#include "strings.en.inc"
#undef STR
 Count
};

using TextTable = std::array<const wchar_t*,static_cast<size_t>(Text::Count)>;
constexpr TextTable englishText=[] {
 TextTable table{};
#define STR(id, value) table[static_cast<size_t>(Text::id)]=value;
#include "strings.en.inc"
#undef STR
 return table;
}();
constexpr TextTable chineseText=[] {
 TextTable table{};
#define STR(id, value) table[static_cast<size_t>(Text::id)]=value;
#include "strings.zh-CN.inc"
#undef STR
 return table;
}();
static_assert([]{
 for(size_t i=0;i<englishText.size();++i)
  if(!englishText[i]||!chineseText[i])return false;
 return true;
}(),"Every string must be translated in both languages.");

constexpr auto languages={Language::English,Language::SimplifiedChinese};
constexpr const wchar_t* languageName(Language language) {
 return language==Language::SimplifiedChinese?L"简体中文":L"English";
}
constexpr const wchar_t* languageKey(Language language) {
 return language==Language::SimplifiedChinese?L"zh-CN":L"en";
}
constexpr Language languageForWindowsUI(LANGID id) {
 if(PRIMARYLANGID(id)==LANG_CHINESE&&
  (SUBLANGID(id)==SUBLANG_CHINESE_SIMPLIFIED||SUBLANGID(id)==SUBLANG_CHINESE_SINGAPORE))
  return Language::SimplifiedChinese;
 return Language::English;
}
