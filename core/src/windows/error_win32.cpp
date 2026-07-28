#include <core/error.h>

#include <windows.h>

namespace Core {

    Error GetSystemLastError() {
        DWORD code = GetLastError();

        // Windows sometimes returns 0 even after failure
        // Ensure non-zero failure code
        u32 c = (code == 0) ? 1u : u32(code);

        return MakeError(Facility::Win32, c);
    }

}