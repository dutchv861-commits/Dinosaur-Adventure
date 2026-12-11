#pragma once

#include "platform/platform.hpp"
#include "platform/presenter.hpp"
#include <cstdint>

namespace dino {

// Zero-dependency Win32 implementation of IPlatform (P3-6):
//  - Per-monitor DPI-aware window supporting 720p/1080p windowed, borderless fullscreen,
//    AND true exclusive 1080p @ 60Hz fullscreen (ChangeDisplaySettingsExW + clean Alt+Tab/Shutdown restore)
//  - Pluggable IPresenter backend: GPU hardware-accelerated OpenGL (GlPresenter + WGL VSync)
//    with automatic seamless fallback to zero-flicker GDI DIBSection software presenter (GdiPresenter)
//  - Native-resolution ClearType Chinese/English UI overlay with real GetTextExtentPoint32W auto-fit boxes
//  - QPC monotonic clock + 60Hz frame pacing + Keyboard + Throttled XInput Gamepad + Unicode error dialogs
class Win32Platform final : public IPlatform {
public:
    bool Init(const char* utf8Title, DisplayMode initialMode = DISP_1080P_WINDOW) noexcept override;
    void Shutdown() noexcept override;

    void SetWindowTitleUtf8(const char* utf8Title) noexcept override;
    void ApplyDisplayMode(DisplayMode mode) noexcept override;
    DisplayMode GetDisplayMode() const noexcept override { return displayMode_; }

    PresenterKind GetPresenterKind() const noexcept override;
    const char*   GetPresenterName() const noexcept override;
    bool          HasHardwareVsync() const noexcept override;

    bool PollEvents() noexcept override;

    uint16_t SampleActionHeld(const KeyBindings& keys) const noexcept override;
    bool ConsumeDebugToggle() noexcept override;
    bool ConsumeMuteToggle() noexcept override;
    bool ConsumeLangToggle() noexcept override;
    bool ConsumeFullscreenToggle() noexcept override;
    bool ConsumeGuideShortcut() noexcept override;
    bool ConsumeConfirm() noexcept override;
    bool ConsumeCancel() noexcept override;
    int8_t ConsumeDirectRolePick() noexcept override;
    int  ConsumeLastKeyDown() noexcept override;

    void Present(const uint32_t* framebuffer, const UiOverlay* ui = nullptr) noexcept override;

    double NowSeconds() const noexcept override;
    void PaceFrame60Hz(double frameStartSec) const noexcept override;
    void SleepMs(uint32_t ms) const noexcept override;

    // Static helpers (also exposed cross-platform via dino::PlatformFS::*)
    static bool RenderSnapshot1080pBmp(const char* outBmpPath, const uint32_t* framebuffer, const UiOverlay* ui) noexcept;
    static bool ResolveAssetPath(const char* relPath, char* outPath, size_t outCap) noexcept;
    static void InitSessionLogger() noexcept;
    static bool LoadSaveData(SaveData& outSave, SaveLoadStatus* outStatus = nullptr, uint32_t* outFromVersion = nullptr) noexcept;
    static bool WriteSaveData(const SaveData& save) noexcept;
    static bool LoadSaveDataAt(const char* savePath, SaveData& outSave, SaveLoadStatus* outStatus = nullptr, uint32_t* outFromVersion = nullptr) noexcept;
    static bool WriteSaveDataAt(const char* savePath, const SaveData& save) noexcept;
    static const char* VkToShortName(uint16_t vk) noexcept;
    static void ShowErrorBox(const char* utf8Title, const char* utf8Message) noexcept;

private:
    void*       hwnd_              = nullptr;
    void*       hdc_               = nullptr;
    IPresenter* presenter_         = nullptr;
    int         clientW_           = 1280;
    int         clientH_           = 720;
    int64_t     qpcFreq_           = 1;
    bool        running_           = true;
    bool        timerPeriod_       = false;
    bool        exclusiveActive_   = false;
    wchar_t     exclusiveDev_[32]  = {};
    DisplayMode displayMode_       = DISP_1080P_WINDOW;

    uint8_t     keyDown_[256];
    bool        debugToggleQueued_      = false;
    bool        muteToggleQueued_       = false;
    bool        langToggleQueued_       = false;
    bool        fullscreenToggleQueued_ = false;
    bool        guideShortcutQueued_    = false;
    bool        confirmQueued_          = false;
    bool        cancelQueued_           = false;
    int8_t      directRoleQueued_       = -1;
    int         lastKeyDown_            = 0;

    mutable bool    xinputConnected_    = false;
    mutable uint8_t xinputRetryCounter_ = 0;

    bool EnterExclusiveDisplayMode(void* hMonitor, int& outW, int& outH) noexcept;
    void RestoreExclusiveDisplayMode() noexcept;

    static intptr_t __stdcall StaticWndProc(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp);
    intptr_t HandleMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp) noexcept;
};

} // namespace dino
