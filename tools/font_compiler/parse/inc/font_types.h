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
        Container::Array<HorizontalMetric> metrics;
    };

    struct VheaTable {
        u32 version = 0;

        i16 ascender = 0;
        i16 descender = 0;
        i16 lineGap = 0;

        u16 advanceHeightMax = 0;

        i16 minTopSideBearing = 0;
        i16 minBottomSideBearing = 0;
        i16 yMaxExtent = 0;

        i16 caretSlopeRise = 0;
        i16 caretSlopeRun = 0;
        i16 caretOffset = 0;

        i16 metricDataFormat = 0;
        u16 numberOfVMetrics = 0;
    };

    struct VerticalMetric {
        u16 advanceHeight = 0;
        i16 topSideBearing = 0;
    };

    struct VmtxTable {
        Container::Array<VerticalMetric> metrics;

        u32 fullMetricCount = 0;
        u32 compressedMetricCount = 0;
    };

    struct LocaTable {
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

    enum class CompositePositioningMode : u8 {
        XYOffset,
        PointMatch
    };

    struct CompositeGlyphComponent {
        GlyphTransform transform = {};

        u16 glyphIndex = 0;
        u16 flags = 0;

        // Valid when positioningMode == PointMatch.
        u16 parentPointIndex = 0;
        u16 componentPointIndex = 0;

        CompositePositioningMode positioningMode = CompositePositioningMode::XYOffset;
    };

    struct GlyphPhantomPoints {
        GlyphOutlinePoint leftSideBearing = {};
        GlyphOutlinePoint advanceWidth = {};

        GlyphOutlinePoint topOrigin = {};
        GlyphOutlinePoint advanceHeight = {};

        bool hasHorizontal = false;
        bool hasVertical = false;
    };

    struct GlyphOutline {
        Container::Array<GlyphOutlinePoint> points;
        Container::Array<GlyphSegment> segments;
        Container::Array<GlyphContour> contours;
    };

    struct CompositeGlyph {
        Container::Array<CompositeGlyphComponent> components;
        GlyphOutline resolvedOutline;
        GlyphPhantomPoints phantomPoints;
    };

    struct SimpleGlyph {
        Container::Array<u16> contourEndPoints;
        Container::Array<GlyphPoint> points;
        // Normalized, directly traversable outline.
        GlyphOutline outline;
        GlyphPhantomPoints phantomPoints;
    };

    enum class GlyphResolveState : u8 {
        Unresolved,
        Resolving,
        Resolved
    };

    struct GlyfTable {
        // Empty glyphs contain a zero-initialized header and haveData=false.
        Container::Array<GlyphHeader> headers;
        Container::Array<u8> hasData;
        Container::Array<SimpleGlyph> simpleGlyphs;
        Container::Array<CompositeGlyph> compositeGlyphs;
        Container::Array<GlyphResolveState> resolveStates;
    };

    constexpr u32 kMaxTables = 256;

    struct ParsedFont {
        HeadTable head = {};
        MaxpTable maxp = {};

        CmapTable cmap = {};

        HheaTable hhea = {};
        HmtxTable hmtx = {};

        VheaTable vhea = {};
        VmtxTable vmtx = {};
        bool hasVerticalMetrics = false;

        GlyfTable glyf = {};

        // Coming next:
        // OS2Table os2;
        // GdefTable gdef;
        // GsubTable gsub;
        // GposTable gpos;
    };

    struct ParseResult {
        FontType type = FontType::Unknown;
        OffsetTable offsetTable = {};

        TableRecord tables[kMaxTables] = {};
        u32 tableCount = 0;

        LocaTable loca = {};
        ParsedFont font = {};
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

    inline constexpr u32 kTagHead = MakeTag('h', 'e', 'a', 'd');
    inline constexpr u32 kTagMaxp = MakeTag('m', 'a', 'x', 'p');
    inline constexpr u32 kTagCmap = MakeTag('c', 'm', 'a', 'p');
    inline constexpr u32 kTagHhea = MakeTag('h', 'h', 'e', 'a');
    inline constexpr u32 kTagHmtx = MakeTag('h', 'm', 't', 'x');
    inline constexpr u32 kTagLoca = MakeTag('l', 'o', 'c', 'a');
    inline constexpr u32 kTagGlyf = MakeTag('g', 'l', 'y', 'f');
    inline constexpr u32 kTagVhea = MakeTag('v', 'h', 'e', 'a');
    inline constexpr u32 kTagVmtx = MakeTag('v', 'm', 't', 'x');
    
}

#endif