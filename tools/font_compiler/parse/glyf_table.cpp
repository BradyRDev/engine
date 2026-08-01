#include "glyf_table.h"
#include "loca_table.h"

#include "font_endian.h"

namespace Font {
	

    static bool GlyphHeader_ParseGlyphHeader(const u8* glyphData, u32 glyphLength, GlyphHeader* outHeader) {

        if(glyphData == nullptr || outHeader == nullptr) {
            return false;
        }

        static constexpr u32 kGlyphHeaderSize = 10;

        if(glyphLength < kGlyphHeaderSize) {
            return false;
        }

        GlyphHeader header = {};

        header.numContours = ReadSignedBigEndian16(glyphData + 0);
        header.xMin = ReadSignedBigEndian16(glyphData + 2);
        header.yMin = ReadSignedBigEndian16(glyphData + 4);
        header.xMax = ReadSignedBigEndian16(glyphData + 6);
        header.yMax = ReadSignedBigEndian16(glyphData + 8);

        *outHeader = header;
        return true;
    }

    bool GlyfTable_Parse(const FontFile& file, ParseResult* result) {

        if(result == nullptr) {
            std::printf("Font glyf error: parse result is null.\n");
            return false;
        }

        result->glyf = {};

        if(file.data == nullptr) {
            std::printf("Font glyf error: font file has no data.\n");
            return false;
        }

        const TableRecord* glyfRecord = FindTable(*result, kTagGlyf);

        if(glyfRecord == nullptr) {
            std::printf("Font glyf error: required 'glyf' table is missing.\n");
            return false;
        }

        const u64 tableOffset = glyfRecord->offset;

        const u64 tableLength = glyfRecord->length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font glyf error: table lies outside file bounds.\n");
            return false;
        }

        const u8* tableData = file.data + tableOffset;

        const u32 glyphCount = result->maxp.numGlyphs;

        GlyfTable table = {};

        table.headers.resize(glyphCount);
        table.hasData.resize(glyphCount);

        for(u32 glyphIndex = 0; glyphIndex < glyphCount; ++glyphIndex) {
            u32 glyphOffset = 0;
            u32 glyphLength = 0;

            if(!LocaTable_GetGlyphRange(result->loca, glyphIndex, &glyphOffset, &glyphLength)) {
                std::printf("Font glyf error: failed to retrieve glyph range for glyph %u.\n", glyphIndex);
                return false;
            }

            if(glyphLength == 0) {
                table.hasData[glyphIndex] = 0;
                continue;
            }

            if(glyphOffset > tableLength || glyphLength > tableLength - glyphOffset) {
                std::printf("Font glyf error: glyph %u extends beyond the 'glyf' table.\n", glyphIndex);
                return false;
            }

            if(glyphLength < 10) {
                std::printf("Font glyf error: glyph %u is too small to contain a glyph header.\n", glyphIndex);
                return false;
            }

            const u8* glyphData = tableData + glyphOffset;

            GlyphHeader header = {};

            if(!GlyphHeader_ParseGlyphHeader(glyphData, glyphLength, &header)) {
                std::printf("Font glyf error: failed to parse header for glyph %u.\n", glyphIndex);
                return false;
            }

            table.headers[glyphIndex] = header;
            table.hasData[glyphIndex] = 1;
        }

        result->glyf = std::move(table);

        return true;
    }

    bool GlyfTable_GetGlyphHeader(const GlyfTable& table, u32 glyphIndex, const GlyphHeader** outHeader) {
        if(outHeader == nullptr) {
            return false;
        }

        *outHeader = nullptr;

        if(glyphIndex >= table.headers.size() || glyphIndex >= table.hasData.size())
        {
            return false;
        }

        if(table.hasData[glyphIndex] == 0) {
            return false;
        }

        *outHeader = &table.headers[glyphIndex];
        return true;
    }
}