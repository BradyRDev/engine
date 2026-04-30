#include <engine_core/error.h>

#include <cstdio>

namespace ENGINE {

    u32 Error_ToString(Error e, char* dst, u32 dstSize) {
        if(!dst || dstSize == 0) return 0;

        if(e == OK) {
            int n = std::snprintf(dst, dstSize, "OK");
            return (n < 0) ? 0u : u32(n);
        }

        const u32 fac = u32(Error_Facility(e));
        const u32 code = Error_Code(e);

        int n = std::snprintf(dst, dstSize, "ERR(0x%08X) fac=%u code=%u", e, fac, code);

        return (n < 0) ? 0u : u32(n);
    }

}