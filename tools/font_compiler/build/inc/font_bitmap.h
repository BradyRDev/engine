#ifndef FONT_BITMAP_H_
#define FONT_BITMAP_H_

namespace Font {

    struct FontGlyphBitmap;

    bool FontBitmap_WriteBMP(const char* path, const FontGlyphBitmap& bitmap);
}

#endif