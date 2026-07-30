#ifndef WM_FONT_FILE_H_
#define WM_FONT_FILE_H_

#include <cstdint>

namespace Font {
    struct FontFile {
        uint8_t* data = nullptr;
        uint64_t size = 0;
    };

    bool FontFile_Load(const char* path, FontFile* outFont);
    void FontFile_Free(FontFile* font);
}

#endif