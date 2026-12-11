#ifndef FONT_CMAP_TABLE_H_
#define FONT_CMAP_TABLE_H_

#include <font_file.h>
#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct CmapEncodingRecord {
        u16 platformId = 0;
        u16 encodingId = 0;

        // Relative to the beginning of the cmap table.
        u32 offset = 0;

        // Read from the beginning of the referenced subtable.
        u16 format = 0;
    };

    struct CmapMapping {
        u32 codePoint = 0;
        u32 glyphIndex = 0;

        bool operator==(const CmapMapping& other) const {
            return codePoint == other.codePoint;
        }

        bool operator<(const CmapMapping& other) const {
            return codePoint < other.codePoint;
        }
    };

    static constexpr u32 CMAP_INVALID_RECORD_INDEX = 0xFFFFFFFFu;

    struct CmapTable {
        u16 version = 0;

        Container::Array<CmapEncodingRecord> encodingRecords;
        Container::Array<CmapMapping> mappings;

        u32 selectedRecordIndex = CMAP_INVALID_RECORD_INDEX;
        u16 selectedFormat = 0;
    };

	bool CmapTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, CmapTable* outTable);

	bool CmapTable_FindGlyph(const CmapTable& table, u32 codePoint, u32* outGlyphIndex);
}

#endif