#include "Assets.h"
#include <filesystem>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace {

fs::path exeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n == MAX_PATH) return {};
    return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return {};
    return fs::weakly_canonical(buf).parent_path();
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
}

}  // namespace

const std::string& assetDir() {
    static const std::string dir = [] {
        std::error_code ec;
        fs::path local = exeDir() / "assets";
        // fopen 등이 시스템 코드페이지 경로를 받으므로 u8string이 아닌 string으로 (한글 사용자 폴더 대응)
        if (fs::exists(local / "shaders", ec)) return (local / "").generic_string();
        return std::string(ASSET_DIR);
    }();
    return dir;
}
