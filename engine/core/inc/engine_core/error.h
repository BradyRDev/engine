#ifndef ENGINE_ERROR_H_
#define ENGINE_ERROR_H_

#include <engine_core/types.h>

namespace ENGINE {

    // Facilities are "subsystems" that own a code space.
    // Keep these stable; changing them breaks compatibility with logs/telemetry.
    enum class Facility : u8 {
        Engine = 1,
        Win32 = 2,
        IO = 3,
        Asset = 4,
        Render = 5,
        // Add more as needed...
    };

    // 32-bit layout (simple + effective):
    // bit 31: severity (0 = success, 1 = failure)
    // bits 24-30: facility (7 bits -> 0..127)
    // bits 0-23: code (24 bits)
    //
    // 0 is reserved for OK (success).
    using Error = u32;
    constexpr Error OK = 0;

    constexpr bool Error_Ok(Error e) { return e == OK; }
    constexpr bool Error_Fail(Error e) { return e != OK; }

    constexpr Facility Error_Facility(Error e) {
        return static_cast<Facility>((e >> 24) & 0x7Fu);
    }

    constexpr u32 Error_Code(Error e) {
        return (e & 0x00FFFFFFu);
    }

    constexpr Error MakeError(Facility fac, u32 code) {
        // code must be non-zero (0 is OK)
        // We don't assert here to keep it constexpr-friendly.
        return (1u << 31) | (u32(fac) << 24) | (code & 0x00FFFFFFu);
    }

    // A few core engine errors (small but useful)
    namespace ERROR_CODE {
        constexpr Error Unknown = MakeError(Facility::Engine, 1);
        constexpr Error InvalidArgument = MakeError(Facility::Engine, 2);
        constexpr Error NotFound = MakeError(Facility::Engine, 3);
        constexpr Error OutOfMemory = MakeError(Facility::Engine, 4);
        constexpr Error InitFail = MakeError(Facility::Engine, 5);
        constexpr Error IOError = MakeError(Facility::IO, 1);
        constexpr Error RenderInitFail = MakeError(Facility::Render, 1);
    }

    // Lightweight value-or-error wrapper (no allocations).
    // Requires T to be default-constructible OR use a pointer/optional-like T.
    template<typename T>
    struct ErrorOr {
        T value{};
        Error err = OK;

        constexpr bool ok() const { return err == OK; }
        constexpr explicit operator bool() const { return ok(); }

        static constexpr ErrorOr Success(T v) {
            ErrorOr out;
            out.value = v;
            out.err = OK;
            return out;
        }
        static constexpr ErrorOr Failure(Error e) {
            ErrorOr out;
            out.err = e;
            return out;
        }
    };

    // Platform-agnostic "last system error" hook.
    // On Windows this uses GetLastError().
    // On other platforms you can later map errno, etc.
    Error GetSystemLastError();

    // Optional: format to a readable string (caller supplies buffer; no allocations)
    // Returns number of chars written (excluding null).
    u32 Error_ToString(Error e, char* dst, u32 dstSize);

}

#define ENGINE_SUCCEEDED(e) (::ENGINE::Error_Ok(e))
#define ENGINE_FAILED(e)    (::ENGINE::Error_Fail(e))

#define ENGINE_RETURN_IF_FAILED(expr) \
    do { \
        const ::ENGINE::Error _e = (expr); \
        if(::ENGINE::Error_Fail(_e)) return _e; \
    } while(0)

#endif