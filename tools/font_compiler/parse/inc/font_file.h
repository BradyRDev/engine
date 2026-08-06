#ifndef FONT_FILE_H_
#define FONT_FILE_H_

#include <core/types.h>

namespace Font {
    struct FontFile {
        u8* data = nullptr;
        u64 size = 0;
    };

    bool FontFile_Load(const char* path, FontFile* outFont);
    void FontFile_Free(FontFile* font);
}

#endif