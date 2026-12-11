#include "core/alloc_tracker.hpp"
#include "game/game.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

// Global operator new/delete instrumentation to guarantee FR-24 (zero heap allocs per frame!)
void* operator new(std::size_t sz) {
    dino::AllocStats::OnAlloc(sz);
    void* p = std::malloc(sz ? sz : 1);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    if (p) {
        dino::AllocStats::OnFree();
        std::free(p);
    }
}

void operator delete(void* p, std::size_t) noexcept {
    if (p) {
        dino::AllocStats::OnFree();
        std::free(p);
    }
}

int main(int argc, char** argv) {
    // Placement-new inside static BSS storage defined in game.cpp (same TU as Game methods -> zero ODR risk!)
    dino::Game* game = dino::CreateStaticGameInstance();

    // Optional offline 1920x1080 UI verification dump: dino_mario.exe --dump-screens <dir>
    if (argc >= 3 && std::strcmp(argv[1], "--dump-screens") == 0) {
        char path[320];
        game->RenderScreenForSnapshot(dino::SCR_TITLE, dino::LANG_ZH);
        std::snprintf(path, sizeof(path), "%s/ui1080_title_zh.bmp", argv[2]);
        dino::PlatformFS::RenderSnapshot1080pBmp(path, game->GetRenderer().Framebuffer(), &game->GetUiOverlay());

        game->RenderScreenForSnapshot(dino::SCR_TITLE, dino::LANG_EN);
        std::snprintf(path, sizeof(path), "%s/ui1080_title_en.bmp", argv[2]);
        dino::PlatformFS::RenderSnapshot1080pBmp(path, game->GetRenderer().Framebuffer(), &game->GetUiOverlay());

        game->RenderScreenForSnapshot(dino::SCR_ROLE_GUIDE, dino::LANG_ZH, 0);
        std::snprintf(path, sizeof(path), "%s/ui1080_guide1_zh.bmp", argv[2]);
        dino::PlatformFS::RenderSnapshot1080pBmp(path, game->GetRenderer().Framebuffer(), &game->GetUiOverlay());

        game->RenderScreenForSnapshot(dino::SCR_ROLE_GUIDE, dino::LANG_ZH, 1);
        std::snprintf(path, sizeof(path), "%s/ui1080_guide2_zh.bmp", argv[2]);
        dino::PlatformFS::RenderSnapshot1080pBmp(path, game->GetRenderer().Framebuffer(), &game->GetUiOverlay());

        game->RenderScreenForSnapshot(dino::SCR_ROLE_SELECT, dino::LANG_ZH);
        std::snprintf(path, sizeof(path), "%s/ui1080_select_zh.bmp", argv[2]);
        dino::PlatformFS::RenderSnapshot1080pBmp(path, game->GetRenderer().Framebuffer(), &game->GetUiOverlay());

        dino::DestroyStaticGameInstance(game);
        return 0;
    }

    if (!game->Init()) {
        dino::DestroyStaticGameInstance(game);
        return 1;
    }
    game->Run();
    game->Shutdown();
    dino::DestroyStaticGameInstance(game);
    return 0;
}
