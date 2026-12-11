#ifndef FONT_GLYF_TABLE_H_
#define FONT_GLYF_TABLE_H_

#include "font_types.h"
#include "font_file.h"

#include <core/types.h>
#include <hmtx_table.h>
#include <vmtx_table.h>
#include <loca_table.h>

namespace Font {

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
        GlyphSegmentType type =
            GlyphSegmentType::Line;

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

        u16 parentPointIndex = 0;
        u16 componentPointIndex = 0;

        CompositePositioningMode positioningMode =
            CompositePositioningMode::XYOffset;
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

        GlyphOutline outline;
        GlyphPhantomPoints phantomPoints;
    };

    enum class GlyphResolveState : u8 {
        Unresolved,
        Resolving,
        Resolved
    };

    struct GlyfTable {
        Container::Array<GlyphHeader> headers;
        Container::Array<u8> hasData;

        Container::Array<SimpleGlyph> simpleGlyphs;
        Container::Array<CompositeGlyph> compositeGlyphs;

        Container::Array<GlyphResolveState> resolveStates;
    };

	bool GlyfTable_Parse(const FontFile& file, const TableRecord& record, const LocaTable& loca, u16 numGlyphs,
                         const HmtxTable& hmtx, const VmtxTable* vmtx, GlyfTable* outTable);

	bool GlyfTable_GetGlyphHeader(const GlyfTable& table, u32 glyphIndex, const GlyphHeader** outHeader);

	bool GlyfTable_GetSimpleGlyph(const GlyfTable& table, u32 glyphIndex, const SimpleGlyph** outGlyph);

	bool GlyfTable_GetCompositeGlyph(const GlyfTable& table, u32 glyphIndex, const CompositeGlyph** outGlyph);

	bool GlyfTable_GetResolvedOutline(const GlyfTable& table, u32 glyphIndex, const GlyphOutline** outOutline);
}

#endif