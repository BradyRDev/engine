#include "font_file.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Font {

    static bool EndsWithIgnoreCase(const char* str, const char* suffix) {
        if(!str || !suffix)
            return false;

        size_t strLen = std::strlen(str);
        size_t suffixLen = std::strlen(suffix);

        if(suffixLen > strLen)
            return false;

        const char* a = str + strLen - suffixLen;
        const char* b = suffix;

        while(*a && *b) {
            char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
            char cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;

            if(ca != cb)
                return false;

            ++a;
            ++b;
        }

        return true;
    }

    bool FontFile_Load(const char* path, FontFile* outFont) {
        if(!path || !outFont)
            return false;

        *outFont = {};

        if(!EndsWithIgnoreCase(path, ".ttf") &&
            !EndsWithIgnoreCase(path, ".otf")) {
            std::printf("Font error: expected .ttf or .otf file.\n");
            return false;
        }

        FILE* file = nullptr;
        fopen_s(&file, path, "rb");

        if(!file) {
            std::printf("Font error: failed to open file: %s\n", path);
            return false;
        }

        fseek(file, 0, SEEK_END);
        long fileSize = ftell(file);
        fseek(file, 0, SEEK_SET);

        if(fileSize <= 0) {
            std::printf("Font error: empty or invalid file.\n");
            fclose(file);
            return false;
        }

        constexpr uint64_t MaxFontFileSize = 64ull * 1024ull * 1024ull;

        if((uint64_t)fileSize > MaxFontFileSize) {
            std::printf("Font error: file too large.\n");
            fclose(file);
            return false;
        }

        uint8_t* data = (uint8_t*)std::malloc((size_t)fileSize);

        if(!data) {
            std::printf("Font error: failed to allocate memory.\n");
            fclose(file);
            return false;
        }

        size_t bytesRead = fread(data, 1, (size_t)fileSize, file);
        fclose(file);

        if(bytesRead != (size_t)fileSize) {
            std::printf("Font error: failed to read entire file.\n");
            std::free(data);
            return false;
        }

        outFont->data = data;
        outFont->size = (uint64_t)fileSize;

        return true;
    }

    void FontFile_Free(FontFile* font) {
        if(!font)
            return;

        std::free(font->data);
        *font = {};
    }
}