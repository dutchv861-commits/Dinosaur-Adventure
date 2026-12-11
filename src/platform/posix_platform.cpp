#include "platform/platform.hpp"
#include "core/log.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#ifndef _WIN32

#include <sys/stat.h>
#include <unistd.h>

namespace dino {

namespace {

bool IsRegularFilePosix(const char* p) noexcept {
    struct stat st = {};
    return p && p[0] && (::stat(p, &st) == 0) && S_ISREG(st.st_mode);
}

class PosixHeadlessPlatform final : public IPlatform {
public:
    bool Init(const char*, DisplayMode mode) noexcept override {
        mode_ = mode;
        return true;
    }
    void Shutdown() noexcept override {}
    void SetWindowTitleUtf8(const char*) noexcept override {}
    void ApplyDisplayMode(DisplayMode mode) noexcept override { mode_ = mode; }
    DisplayMode GetDisplayMode() const noexcept override { return mode_; }

    PresenterKind GetPresenterKind() const noexcept override { return PRESENTER_GDI_SW; }
    const char*   GetPresenterName() const noexcept override { return "POSIX-Headless"; }
    bool          HasHardwareVsync() const noexcept override { return false; }

    bool     PollEvents() noexcept override { return false; }
    uint16_t SampleActionHeld(const KeyBindings&) const noexcept override { return 0; }
    bool     ConsumeDebugToggle() noexcept override { return false; }
    bool     ConsumeMuteToggle() noexcept override { return false; }
    bool     ConsumeLangToggle() noexcept override { return false; }
    bool     ConsumeFullscreenToggle() noexcept override { return false; }
    bool     ConsumeGuideShortcut() noexcept override { return false; }
    bool     ConsumeConfirm() noexcept override { return false; }
    bool     ConsumeCancel() noexcept override { return false; }
    int8_t   ConsumeDirectRolePick() noexcept override { return -1; }
    int      ConsumeLastKeyDown() noexcept override { return 0; }

    void   Present(const uint32_t*, const UiOverlay*) noexcept override {}
    double NowSeconds() const noexcept override {
        using clock = std::chrono::steady_clock;
        return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
    }
    void PaceFrame60Hz(double frameStartSec) const noexcept override {
        double rem = FIXED_DT_D - (NowSeconds() - frameStartSec);
        if (rem > 0.001) std::this_thread::sleep_for(std::chrono::duration<double>(rem));
    }
    void SleepMs(uint32_t ms) const noexcept override {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }

private:
    DisplayMode mode_ = DISP_1080P_WINDOW;
};

PosixHeadlessPlatform g_posixPlatform;

} // namespace

IPlatform& GetDefaultPlatform() noexcept { return g_posixPlatform; }

namespace PlatformFS {

bool ResolveAssetPath(const char* relPath, char* outPath, size_t outCap) noexcept {
    if (!relPath || !relPath[0] || !outPath || outCap < 16) return false;
    if (relPath[0] == '/') {
        if (!IsRegularFilePosix(relPath)) return false;
        std::snprintf(outPath, outCap, "%s", relPath);
        return true;
    }
    char exePath[512] = {};
    ssize_t n = ::readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (n > 0) {
        exePath[n] = '\0';
        char* slash = std::strrchr(exePath, '/');
        if (slash) *slash = '\0';
        const char* prefixes[4] = {"", "/..", "/../..", "/../../.."};
        for (int i = 0; i < 4; ++i) {
            std::snprintf(outPath, outCap, "%s%s/%s", exePath, prefixes[i], relPath);
            if (IsRegularFilePosix(outPath)) return true;
        }
    }
    if (IsRegularFilePosix(relPath)) {
        std::snprintf(outPath, outCap, "%s", relPath);
        return true;
    }
    return false;
}

void InitSessionLogger() noexcept {
    Logger::SetLogFilePath("dino_log.txt");
    Logger::ResetSessionLog();
}

bool WriteSaveDataAt(const char* path, const SaveData& save) noexcept {
    if (!path || !path[0]) return false;
    char tmp[528] = {};
    std::snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE* f = std::fopen(tmp, "wb");
    if (!f) return false;
    size_t w = std::fwrite(&save, 1, sizeof(SaveData), f);
    std::fflush(f);
    ::fsync(::fileno(f));
    std::fclose(f);
    if (w != sizeof(SaveData) || std::rename(tmp, path) != 0) {
        std::remove(tmp);
        return false;
    }
    return true;
}

bool LoadSaveDataAt(const char* path, SaveData& outSave, SaveLoadStatus* outStatus, uint32_t* outFromVersion) noexcept {
    outSave.SetDefaults();
    if (outStatus) *outStatus = SAVE_LOAD_NOT_FOUND;
    if (outFromVersion) *outFromVersion = 0u;
    FILE* f = path ? std::fopen(path, "rb") : nullptr;
    if (!f) return false;
    uint8_t raw[512] = {};
    size_t n = std::fread(raw, 1, sizeof(raw), f);
    std::fclose(f);
    if (n < sizeof(SaveHeader)) {
        if (outStatus) *outStatus = SAVE_LOAD_RESET_CORRUPT;
        return false;
    }
    SaveHeader hdr = {};
    std::memcpy(&hdr, raw, sizeof(SaveHeader));
    if (outFromVersion) *outFromVersion = hdr.version;
    if (hdr.magic == SaveData::MAGIC && hdr.version == SaveData::CURRENT_VERSION && n == sizeof(SaveData)) {
        std::memcpy(&outSave, raw, sizeof(SaveData));
        outSave.Sanitize();
        if (outStatus) *outStatus = SAVE_LOAD_OK;
        return true;
    }
    if (hdr.magic == SaveData::MAGIC && hdr.version == 2u && n == sizeof(SaveDataV2)) {
        SaveDataV2 oldV2 = {};
        std::memcpy(&oldV2, raw, sizeof(SaveDataV2));
        MigrateSaveV2ToV3(oldV2, outSave);
        WriteSaveDataAt(path, outSave);
        if (outStatus) *outStatus = SAVE_LOAD_MIGRATED;
        return true;
    }
    if (hdr.magic == SaveData::MAGIC && hdr.version == 1u && n == sizeof(SaveDataV1)) {
        SaveDataV1 oldV1 = {};
        std::memcpy(&oldV1, raw, sizeof(SaveDataV1));
        MigrateSaveV1ToV3(oldV1, outSave);
        WriteSaveDataAt(path, outSave);
        if (outStatus) *outStatus = SAVE_LOAD_MIGRATED;
        return true;
    }
    if (outStatus) *outStatus = SAVE_LOAD_RESET_CORRUPT;
    return false;
}

bool LoadSaveData(SaveData& outSave, SaveLoadStatus* outStatus, uint32_t* outFromVersion) noexcept {
    return LoadSaveDataAt("dino_save.dat", outSave, outStatus, outFromVersion);
}

bool WriteSaveData(const SaveData& save) noexcept {
    return WriteSaveDataAt("dino_save.dat", save);
}

const char* VkToShortName(uint16_t vk) noexcept {
    static char single[2] = {0, 0};
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        single[0] = static_cast<char>(vk);
        return single;
    }
    return "KEY";
}

void ShowErrorBox(const char* title, const char* msg) noexcept {
    std::fprintf(stderr, "[ERROR] %s: %s\n", title ? title : "Error", msg ? msg : "");
}

bool RenderSnapshot1080pBmp(const char*, const uint32_t*, const UiOverlay*) noexcept { return false; }

} // namespace PlatformFS

} // namespace dino

#endif // !_WIN32
