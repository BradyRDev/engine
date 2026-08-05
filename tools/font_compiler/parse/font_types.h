#ifndef FONT_TYPES_H_
#define FONT_TYPES_H_

#include <core/types.h>
#include <core/array.h>

namespace Font {

    enum class FontType {
        Unknown,
        TrueType,
        OpenType,
        AppleTrueType,
        Type1
    };

    struct OffsetTable {
        u32 scalerType;

        u16 numTables;
        u16 searchRange;
        u16 entrySelector;
        u16 rangeShift;
    };

    struct TableRecord {
        u32 tag;
        u32 checksum;
        u32 offset;
        u32 length;
    };

    struct HeadTable {
        u32 version = 0;
        u32 fontRevision = 0;
        u32 checksumAdjustment = 0;
        u32 magicNumber = 0;

        u16 flags = 0;
        u16 unitsPerEm = 0;

        i16 xMin = 0;
        i16 yMin = 0;
        i16 xMax = 0;
        i16 yMax = 0;

        u16 macStyle = 0;
        u16 lowestRecPPEM = 0;

        i16 fontDirectionHint = 0;
        i16 indexToLocFormat = 0;
        i16 glyphDataFormat = 0;
    };

    enum class MaxpVersion {
        Unknown,
        Version05,
        Version10
    };

    struct MaxpTable {
        u32 version = 0;
        u16 numGlyphs = 0;

        MaxpVersion parsedVersion = MaxpVersion::Unknown;
    };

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
    };

    struct CmapTable {
        u16 version = 0;

        Container::Array<CmapEncodingRecord> encodingRecords;
        Container::Array<CmapMapping> mappings;

        u32 selectedRecordIndex = 0;
        u16 selectedFormat = 0;
    };

    struct HheaTable {
        u32 version = 0;

        i16 ascender = 0;
        i16 descender = 0;
        i16 lineGap = 0;

        u16 advanceWidthMax = 0;

        i16 minLeftSideBearing = 0;
        i16 minRightSideBearing = 0;
        i16 xMaxExtent = 0;

        i16 caretSlopeRise = 0;
        i16 caretSlopeRun = 0;
        i16 caretOffset = 0;

        i16 metricDataFormat = 0;
        u16 numberOfHMetrics = 0;
    };

    struct HorizontalMetric {
        u16 advanceWidth = 0;
        i16 leftSideBearing = 0;
    };

    struct HmtxTable {
        // One fully expanded metric per glyph.
        Container::Array<HorizontalMetric> metrics;
    };

    struct LocaTable {
        // Normalized byte offsets relative to the beginning of the glyf table.
        //
        // Entry i is the beginning of glyph i.
        // Entry i + 1 is the end of glyph i.
        Container::Array<u32> offsets;
    };

    struct GlyphHeader {

        i16 numContours = 0;

        i16 xMin = 0;
        i16 yMin = 0;

        i16 xMax = 0;
        i16 yMax = 0;
    };

    struct GlyphPoint {
        i16 x = 0;
        i16 y = 0;
        bool onCurve = false;
    };

    enum class GlyphSegmentType : u8 {
        Line,
        Quadratic
    };

    struct GlyphContour {
        u32 firstSegment = 0;
        u32 segmentCount = 0;
    };

    struct GlyphOutlinePoint {
        f32 x = 0.0f;
        f32 y = 0.0f;
    };

    struct GlyphSegment {
        GlyphSegmentType type = GlyphSegmentType::Line;

        GlyphOutlinePoint start = {};
        GlyphOutlinePoint control = {};
        GlyphOutlinePoint end = {};
    };

    struct GlyphTransform {
        f32 xx = 1.0f;
        f32 xy = 0.0f;
        f32 yx = 0.0f;
        f32 yy = 1.0f;

        f32 dx = 0.0f;
        f32 dy = 0.0f;
    };

    struct CompositeGlyphComponent {
        u16 glyphIndex = 0;
        u16 flags = 0;

        GlyphTransform transform = {};
    };

    struct CompositeGlyph {
        Container::Array<CompositeGlyphComponent> components;
    };

    struct SimpleGlyph {
        Container::Array<u16> contourEndPoints;
        Container::Array<GlyphPoint> points;
        // Normalized, directly traversable outline.
        Container::Array<GlyphSegment> segments;
        Container::Array<GlyphContour> contours;
    };

    struct GlyfTable {
        // Empty glyphs contain a zero-initialized header and haveData=false.
        Container::Array<GlyphHeader> headers;
        Container::Array<u8> hasData;
        Container::Array<SimpleGlyph> simpleGlyphs;
        Container::Array<CompositeGlyph> compositeGlyphs;
    };

    constexpr u32 kMaxTables = 256;

    struct ParseResult {
        FontType type = FontType::Unknown;
        OffsetTable offsetTable = {};

        TableRecord tables[kMaxTables] = {};
        u32 tableCount = 0;

        HeadTable head = {};
        MaxpTable maxp = {};
        CmapTable cmap = {};
        HheaTable hhea = {};
        HmtxTable hmtx = {};
        LocaTable loca = {};
        GlyfTable glyf = {};
    };

    constexpr u32 MakeTag(char a, char b, char c, char d) {
        return (u32(u8(a)) << 24) | (u32(u8(b)) << 16) | (u32(u8(c)) << 8) | u32(u8(d));
    }

    inline const TableRecord* FindTable(const ParseResult& result, u32 tag) {
        for(u32 i = 0; i < result.tableCount; ++i) {
            if(result.tables[i].tag == tag) {
                return &result.tables[i];
            }
        }

        return nullptr;
    }

    constexpr u32 kTagHead = MakeTag('h', 'e', 'a', 'd');
    constexpr u32 kTagMaxp = MakeTag('m', 'a', 'x', 'p');
    constexpr u32 kTagCmap = MakeTag('c', 'm', 'a', 'p');
    constexpr u32 kTagHhea = MakeTag('h', 'h', 'e', 'a');
    constexpr u32 kTagHmtx = MakeTag('h', 'm', 't', 'x');
    constexpr u32 kTagLoca = MakeTag('l', 'o', 'c', 'a');
    constexpr u32 kTagGlyf = MakeTag('g', 'l', 'y', 'f');
    
}

#endif