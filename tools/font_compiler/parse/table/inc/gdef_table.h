#ifndef FONT_GDEF_TABLE_H_
#define FONT_GDEF_TABLE_H_

#include <font_file.h>
#include <font_types.h>

#include <core/array.h>
#include <class_def_table.h>
#include <coverage_table.h>
#include <item_variation_store.h>
#include <device_table.h>

namespace Font {

    struct AttachPoint {
        Container::Array<u16> pointIndices;
    };

    struct AttachList {
        CoverageTable coverage = {};
        Container::Array<AttachPoint> attachPoints;
    };

    struct CaretValue {
        u16 format = 0;

        i16 coordinate = 0;
        u16 pointIndex = 0;

        // Format 3 device/variation offset.
        bool hasDeviceTable = false;
        DeviceTable deviceTable = {};
    };

    struct LigGlyph {
        Container::Array<CaretValue> carets;
    };

    struct LigCaretList {
        CoverageTable coverage = {};
        Container::Array<LigGlyph> ligGlyphs;
    };

    struct MarkGlyphSetsDef {
        Container::Array<CoverageTable> sets;
    };

    struct GdefTable {
        u16 majorVersion = 0;
        u16 minorVersion = 0;

        bool hasGlyphClassDef = false;
        ClassDefTable glyphClassDef = {};

        bool hasAttachList = false;
        AttachList attachList = {};

        bool hasMarkAttachClassDef = false;
        ClassDefTable markAttachClassDef = {};

        bool hasLigCaretList = false;
        LigCaretList ligCaretList = {};

        bool hasMarkGlyphSetsDef = false;
        MarkGlyphSetsDef markGlyphSetsDef = {};

        bool hasItemVariationStore = false;
        ItemVariationStore itemVariationStore = {};
    };

    bool GdefTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, GdefTable* outTable);

}

#endif