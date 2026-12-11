#pragma once

#include <cstdio>
#include <cstdarg>
#include <cstring>

namespace dino {

// Lightweight zero-heap diagnostic logger writing to dino_log.txt (and stderr in CLI tools).
// Called only on lifecycle/error events (Init, LoadLevel, Save/Load, Shutdown) — never in 60Hz tick!
struct Logger {
    static inline char logPath_[260] = "dino_log.txt";
    static inline bool fileEnabled_  = false;

    static void SetLogFilePath(const char* path) noexcept {
        if (path && path[0]) {
            std::snprintf(logPath_, sizeof(logPath_), "%s", path);
            fileEnabled_ = true;
        }
    }

    static bool ResetSessionLog() noexcept {
        if (!fileEnabled_) return false;
        FILE* f = std::fopen(logPath_, "wb");
        if (f) {
            std::fputs("=== Dino Adventure Diagnostic Log ===\n", f);
            std::fclose(f);
            return true;
        }
        return false;
    }

    static void Write(const char* level, const char* fmt, ...) noexcept {
        char buf[384];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);

        if (fileEnabled_) {
            FILE* f = std::fopen(logPath_, "ab");
            if (f) {
                std::fprintf(f, "[%s] %s\n", level, buf);
                std::fclose(f);
            }
        }
    }
};

inline void LogInfo(const char* fmt, ...) noexcept {
    char buf[384];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Logger::Write("INFO", "%s", buf);
}

inline void LogWarn(const char* fmt, ...) noexcept {
    char buf[384];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Logger::Write("WARN", "%s", buf);
}

inline void LogErr(const char* fmt, ...) noexcept {
    char buf[384];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Logger::Write("ERROR", "%s", buf);
}

} // namespace dino
