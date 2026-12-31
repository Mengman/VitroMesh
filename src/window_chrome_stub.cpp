#include "window_chrome.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace vitro {

bool configureNativeTitlebar(bool) { return false; }
void updateNativeTitlebarTheme(bool, float) {}
void beginNativeWindowDrag() {}
void performNativeTitlebarDoubleClick() {}

bool isSystemSimplifiedChinese() {
  const char* vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
  for (const char* v : vars) {
    const char* val = std::getenv(v);
    if (!val || !*val) continue;
    std::string s(val);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (s.rfind("zh_cn", 0) == 0 || s.rfind("zh-cn", 0) == 0 || s.rfind("zh_hans", 0) == 0 ||
        s.rfind("zh-hans", 0) == 0 || s.rfind("zh_sg", 0) == 0 || s.rfind("zh-sg", 0) == 0) {
      return true;
    }
    return false;
  }
  return false;
}

bool isSystemDarkMode() { return true; }

std::string findSystemCjkFontPath(int* outFontIndex) {
  if (outFontIndex) *outFontIndex = 0;
  const char* candidates[] = {
      "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
      "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
      "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
  };
  std::error_code ec;
  for (const char* p : candidates) {
    if (fs::exists(p, ec)) return p;
  }
  return {};
}

void setupNativeAppMenu(std::function<void()>, bool) {}
void updateNativeAppMenuLanguage(bool) {}

} // namespace vitro
