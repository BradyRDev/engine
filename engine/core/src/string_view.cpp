#include <engine_core/string_view.h>

namespace ENGINE {

    u64 CStringLen(const char* s) {
        if(!s)
            return 0;
        const char* p = s;
        while(*p)
            ++p;
        return static_cast<u64>(p - s);
    }

    bool SV_Equals(StringView a, StringView b) {
        if(a.size != b.size) return false;
        for(u64 i = 0; i < a.size; ++i) {
            if(a.data[i] != b.data[i]) return false;
        }
        return true;
    }

    bool SV_StartsWith(StringView a, StringView prefix) {
        if(prefix.size > a.size) return false;
        for(u64 i = 0; i < prefix.size; ++i) {
            if(a.data[i] != prefix.data[i]) return false;
        }
        return true;
    }

    bool SV_EndsWith(StringView a, StringView suffix) {
        if(suffix.size > a.size) return false;
        const u64 off = a.size - suffix.size;
        for(u64 i = 0; i < suffix.size; ++i) {
            if(a.data[off + i] != suffix.data[i]) return false;
        }
        return true;
    }

}