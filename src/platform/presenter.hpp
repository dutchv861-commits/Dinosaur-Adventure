#pragma once

#include "core/types.hpp"
#include "render/ui_overlay.hpp"
#include <cstdint>

namespace dino {

enum PresenterKind : uint8_t {
    PRESENTER_GDI_SW = 0, // Portable CPU software DIBSection fallback
    PRESENTER_GL_HW  = 1  // GPU hardware-accelerated OpenGL textured quad + WGL VSync
};

// Pluggable presentation backend interface (P3-6):
// Decouples frame presentation from any single rendering API so OpenGL GPU hardware presentation
// runs by default with automatic seamless fallback to GDI software rendering on legacy GPUs/VMs.
class IPresenter {
public:
    virtual ~IPresenter() noexcept = default;

    virtual PresenterKind Kind() const noexcept = 0;
    virtual const char*   BackendName() const noexcept = 0;
    virtual bool          HasHardwareVsync() const noexcept = 0;
    virtual void          Resize(int clientW, int clientH) noexcept = 0;
    virtual void          Present(const uint32_t* framebuffer, const UiOverlay* ui) noexcept = 0;
    virtual void          Shutdown() noexcept = 0;
};

} // namespace dino
