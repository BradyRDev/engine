#include "parse_dump.h"

#include <font_endian.h>
#include <head_table.h>
#include <maxp_table.h>
#include <cmap_table.h>
#include <hhea_table.h>
#include <hmtx_table.h>
#include <vhea_table.h>
#include <vmtx_table.h>
#include <loca_table.h>
#include <glyf_table.h>
#include <os2_table.h>
#include <gdef_table.h>
#include <gsub_table.h>

#include <cstdio>

namespace Font {

    // ------------------------------------------------------------
    // GSUB Helpers
    // ------------------------------------------------------------

    static void DumpLangSysFeatures(const LangSysTable& langSys, const FeatureList& featureList, const char* indent) {
        if(langSys.requiredFeatureIndex != 0xFFFF) {
            if(langSys.requiredFeatureIndex < featureList.features.size()) {
                const FeatureRecord& feature = featureList.features[langSys.requiredFeatureIndex];

                char tag[5] = {};
                FontTag_ToString(feature.tag, tag);

                std::printf(
                    "%sRequiredFeature: %s (%u)\n",
                    indent,
                    tag,
                    langSys.requiredFeatureIndex);
            }
            else {
                std::printf(
                    "%sRequiredFeature: INVALID (%u)\n",
                    indent,
                    langSys.requiredFeatureIndex);
            }
        }
        else {
            std::printf("%sRequiredFeature: None\n", indent);
        }

        std::printf("%sFeatures:        ", indent);

        if(langSys.featureIndexes.empty()) {
            std::printf("None\n");
            return;
        }

        for(u32 index = 0; index < langSys.featureIndexes.size(); ++index) {
            const u16 featureIndex = langSys.featureIndexes[index];

            if(featureIndex >= featureList.features.size()) {
                std::printf("[INVALID:%u]", featureIndex);
            }
            else {
                const FeatureRecord& feature = featureList.features[featureIndex];

                char tag[5] = {};
                FontTag_ToString(feature.tag, tag);

                std::printf("%s", tag);
            }

            if(index + 1 <
                langSys.featureIndexes.size()) {
                std::printf(", ");
            }
        }

        std::printf("\n");
    }

    static void DumpLookupFlags(const LookupTable& lookup) {
        if(lookup.lookupFlag == 0) {
            return;
        }

        if((lookup.lookupFlag &
            kLookupFlagRightToLeft) != 0) {
            std::printf("      - RightToLeft\n");
        }

        if((lookup.lookupFlag &
            kLookupFlagIgnoreBaseGlyphs) != 0) {
            std::printf("      - IgnoreBaseGlyphs\n");
        }

        if((lookup.lookupFlag &
            kLookupFlagIgnoreLigatures) != 0) {
            std::printf("      - IgnoreLigatures\n");
        }

        if((lookup.lookupFlag &
            kLookupFlagIgnoreMarks) != 0) {
            std::printf("      - IgnoreMarks\n");
        }

        if((lookup.lookupFlag &
            kLookupFlagUseMarkFilteringSet) != 0) {
            std::printf("      - UseMarkFilteringSet\n");
        }

        const u16 markAttachmentType = static_cast<u16>((lookup.lookupFlag & kLookupFlagMarkAttachmentMask) >> 8);

        if(markAttachmentType != 0) {
            std::printf("      - MarkAttachmentType=%u\n", markAttachmentType);
        }
    }

    static const char* GsubLookupTypeToString(u16 lookupType) {
        switch(lookupType) {
            case 1:
                return "Single Substitution";

            case 2:
                return "Multiple Substitution";

            case 3:
                return "Alternate Substitution";

            case 4:
                return "Ligature Substitution";

            case 5:
                return "Contextual Substitution";

            case 6:
                return "Chained Contextual Substitution";

            case 7:
                return "Extension Substitution";

            case 8:
                return "Reverse Chained Single Substitution";

            default:
                return "Unknown";
        }
    }

    // ------------------------------------------------------------
    // OS/2 Semantic Helpers
    // ------------------------------------------------------------

    static constexpr const char* kOS2UnicodeRangeNames[128] = {
        "Basic Latin",                              // 0
        "Latin-1 Supplement",                       // 1
        "Latin Extended-A",                         // 2
        "Latin Extended-B",                         // 3
        "IPA Extensions",                           // 4
        "Spacing Modifier Letters",                 // 5
        "Combining Diacritical Marks",              // 6
        "Greek and Coptic",                         // 7
        "Coptic",                                   // 8
        "Cyrillic",                                 // 9
        "Armenian",                                 // 10
        "Hebrew",                                   // 11
        "Vai",                                      // 12
        "Arabic",                                   // 13
        "NKo",                                      // 14
        "Devanagari",                               // 15
        "Bengali",                                  // 16
        "Gurmukhi",                                 // 17
        "Gujarati",                                 // 18
        "Oriya",                                    // 19
        "Tamil",                                    // 20
        "Telugu",                                   // 21
        "Kannada",                                  // 22
        "Malayalam",                                // 23
        "Thai",                                     // 24
        "Lao",                                      // 25
        "Georgian",                                 // 26
        "Balinese",                                 // 27
        "Hangul Jamo",                              // 28
        "Latin Extended Additional",                // 29
        "Greek Extended",                           // 30
        "General Punctuation",                      // 31

        "Superscripts and Subscripts",              // 32
        "Currency Symbols",                         // 33
        "Combining Marks for Symbols",              // 34
        "Letterlike Symbols",                       // 35
        "Number Forms",                             // 36
        "Arrows",                                   // 37
        "Mathematical Operators",                   // 38
        "Miscellaneous Technical",                  // 39
        "Control Pictures",                         // 40
        "Optical Character Recognition",            // 41
        "Enclosed Alphanumerics",                   // 42
        "Box Drawing",                              // 43
        "Block Elements",                           // 44
        "Geometric Shapes",                         // 45
        "Miscellaneous Symbols",                    // 46
        "Dingbats",                                 // 47
        "CJK Symbols and Punctuation",              // 48
        "Hiragana",                                 // 49
        "Katakana",                                 // 50
        "Bopomofo",                                 // 51
        "Hangul Compatibility Jamo",                // 52
        "Phags-pa",                                 // 53
        "Enclosed CJK Letters and Months",          // 54
        "CJK Compatibility",                        // 55
        "Hangul Syllables",                         // 56
        "Non-Plane 0",                              // 57
        "Phoenician",                               // 58
        "CJK Unified Ideographs",                   // 59
        "Private Use Area",                         // 60
        "CJK Compatibility Ideographs",             // 61
        "Alphabetic Presentation Forms",            // 62
        "Arabic Presentation Forms-A",              // 63

        "Combining Half Marks",                     // 64
        "Vertical Forms / CJK Compatibility",       // 65
        "Small Form Variants",                      // 66
        "Arabic Presentation Forms-B",              // 67
        "Halfwidth and Fullwidth Forms",            // 68
        "Specials",                                 // 69
        "Tibetan",                                  // 70
        "Syriac",                                   // 71
        "Thaana",                                   // 72
        "Sinhala",                                  // 73
        "Myanmar",                                  // 74
        "Ethiopic",                                 // 75
        "Cherokee",                                 // 76
        "Canadian Aboriginal Syllabics",            // 77
        "Ogham",                                    // 78
        "Runic",                                    // 79
        "Khmer",                                    // 80
        "Mongolian",                                // 81
        "Braille Patterns",                         // 82
        "Yi",                                       // 83
        "Philippine Scripts",                       // 84
        "Old Italic",                               // 85
        "Gothic",                                   // 86
        "Deseret",                                  // 87
        "Musical Symbols",                          // 88
        "Mathematical Alphanumeric Symbols",        // 89
        "Private Use Planes 15 and 16",             // 90
        "Variation Selectors",                      // 91
        "Tags",                                     // 92
        "Limbu",                                    // 93
        "Tai Le",                                   // 94
        "New Tai Lue",                              // 95

        "Buginese",                                 // 96
        "Glagolitic",                               // 97
        "Tifinagh",                                 // 98
        "Yijing Hexagram Symbols",                  // 99
        "Syloti Nagri",                             // 100
        "Linear B / Aegean Numbers",                // 101
        "Ancient Greek Numbers",                    // 102
        "Ugaritic",                                 // 103
        "Old Persian",                              // 104
        "Shavian",                                  // 105
        "Osmanya",                                  // 106
        "Cypriot Syllabary",                        // 107
        "Kharoshthi",                               // 108
        "Tai Xuan Jing Symbols",                    // 109
        "Cuneiform",                                // 110
        "Counting Rod Numerals",                    // 111
        "Sundanese",                                // 112
        "Lepcha",                                   // 113
        "Ol Chiki",                                 // 114
        "Saurashtra",                               // 115
        "Kayah Li",                                 // 116
        "Rejang",                                   // 117
        "Cham",                                     // 118
        "Ancient Symbols",                          // 119
        "Phaistos Disc",                            // 120
        "Carian / Lycian / Lydian",                 // 121
        "Domino Tiles / Mahjong Tiles",             // 122

        nullptr,                                    // 123 reserved
        nullptr,                                    // 124 reserved
        nullptr,                                    // 125 reserved
        nullptr,                                    // 126 reserved
        nullptr                                     // 127 reserved
    };

    static constexpr const char* kOS2CodePageRangeNames[64] = {
        "1252 Latin 1",                     // 0
        "1250 Latin 2 / Eastern Europe",    // 1
        "1251 Cyrillic",                    // 2
        "1253 Greek",                       // 3
        "1254 Turkish",                     // 4
        "1255 Hebrew",                      // 5
        "1256 Arabic",                      // 6
        "1257 Windows Baltic",              // 7
        "1258 Vietnamese",                  // 8

        nullptr,                            // 9
        nullptr,                            // 10
        nullptr,                            // 11
        nullptr,                            // 12
        nullptr,                            // 13
        nullptr,                            // 14
        nullptr,                            // 15

        "874 Thai",                         // 16
        "932 JIS / Japan",                  // 17
        "936 Simplified Chinese",           // 18
        "949 Korean Wansung",               // 19
        "950 Traditional Chinese",          // 20
        "1361 Korean Johab",                // 21

        nullptr,                            // 22
        nullptr,                            // 23
        nullptr,                            // 24
        nullptr,                            // 25
        nullptr,                            // 26
        nullptr,                            // 27
        nullptr,                            // 28

        "Macintosh US Roman",               // 29
        "OEM Character Set",                // 30
        "Symbol Character Set",             // 31

        nullptr,                            // 32
        nullptr,                            // 33
        nullptr,                            // 34
        nullptr,                            // 35
        nullptr,                            // 36
        nullptr,                            // 37
        nullptr,                            // 38
        nullptr,                            // 39
        nullptr,                            // 40
        nullptr,                            // 41
        nullptr,                            // 42
        nullptr,                            // 43
        nullptr,                            // 44
        nullptr,                            // 45
        nullptr,                            // 46
        nullptr,                            // 47

        "869 IBM Greek",                    // 48
        "866 MS-DOS Russian",               // 49
        "865 MS-DOS Nordic",                // 50
        "864 Arabic",                       // 51
        "863 MS-DOS Canadian French",       // 52
        "862 Hebrew",                       // 53
        "861 MS-DOS Icelandic",             // 54
        "860 MS-DOS Portuguese",            // 55
        "857 IBM Turkish",                  // 56
        "855 IBM Cyrillic",                 // 57
        "852 Latin 2",                      // 58
        "775 MS-DOS Baltic",                // 59
        "737 Greek",                        // 60
        "708 Arabic",                       // 61
        "850 WE / Latin 1",                 // 62
        "437 US"                            // 63
    };

    static const char* OS2WeightClassToString(u16 weightClass) {
        switch(weightClass) {
            case 100: return "Thin";
            case 200: return "Extra Light";
            case 300: return "Light";
            case 400: return "Regular";
            case 500: return "Medium";
            case 600: return "Semi Bold";
            case 700: return "Bold";
            case 800: return "Extra Bold";
            case 900: return "Black";
            default:  return "Custom";
        }
    }

    static const char* OS2WidthClassToString(u16 widthClass) {
        switch(widthClass) {
            case 1: return "Ultra Condensed";
            case 2: return "Extra Condensed";
            case 3: return "Condensed";
            case 4: return "Semi Condensed";
            case 5: return "Normal";
            case 6: return "Semi Expanded";
            case 7: return "Expanded";
            case 8: return "Extra Expanded";
            case 9: return "Ultra Expanded";
            default: return "Unknown";
        }
    }

    static void DumpOS2TypeFlags(u16 flags) {
        std::printf("TypeFlags:           0x%04X\n", flags);

        if(flags == 0) {
            std::printf("  -Flag: Installable Embedding\n");
            return;
        }

        if((flags & 0x0002) != 0) {
            std::printf("  -Flag: Restricted License Embedding\n");
        }

        if((flags & 0x0004) != 0) {
            std::printf("  -Flag: Preview & Print Embedding\n");
        }

        if((flags & 0x0008) != 0) {
            std::printf("  -Flag: Editable Embedding\n");
        }

        if((flags & 0x0100) != 0) {
            std::printf("  -Flag: No Subsetting\n");
        }

        if((flags & 0x0200) != 0) {
            std::printf("  -Flag: Bitmap Embedding Only\n");
        }
    }

    static const char* OS2FamilyClassToString(u8 familyClass) {
        switch(familyClass) {
            case 0:  return "No Classification";
            case 1:  return "Old Style Serif";
            case 2:  return "Transitional Serif";
            case 3:  return "Modern Serif";
            case 4:  return "Clarendon Serif";
            case 5:  return "Slab Serif";
            case 7:  return "Freeform Serif";
            case 8:  return "Sans Serif";
            case 9:  return "Ornamental";
            case 10: return "Script";
            case 12: return "Symbol";
            default: return "Unknown";
        }
    }

    static void DumpOS2SelectionFlags(u16 version, u16 flags) {
        std::printf("SelectionFlags:       0x%04X\n", flags);

        if(flags == 0) {
            std::printf("  -Flag: None\n");
            return;
        }

        if((flags & 0x0001) != 0) {
            std::printf("  -Flag: Italic\n");
        }

        if((flags & 0x0002) != 0) {
            std::printf("  -Flag: Underscore\n");
        }

        if((flags & 0x0004) != 0) {
            std::printf("  -Flag: Negative\n");
        }

        if((flags & 0x0008) != 0) {
            std::printf("  -Flag: Outlined\n");
        }

        if((flags & 0x0010) != 0) {
            std::printf("  -Flag: Strikeout\n");
        }

        if((flags & 0x0020) != 0) {
            std::printf("  -Flag: Bold\n");
        }

        if((flags & 0x0040) != 0) {
            std::printf("  -Flag: Regular\n");
        }

        if(version >= 4) {
            if((flags & 0x0080) != 0) {
                std::printf("  -Flag: Use Typographic Metrics\n");
            }

            if((flags & 0x0100) != 0) {
                std::printf("  -Flag: WWS\n");
            }

            if((flags & 0x0200) != 0) {
                std::printf("  -Flag: Oblique\n");
            }
        }
    }

    static void DumpOS2Panose(const u8 panose[10]) {
        std::printf(
            "PANOSE:\n"
            "  FamilyKind:        %u\n"
            "  SerifStyle:        %u\n"
            "  Weight:            %u\n"
            "  Proportion:        %u\n"
            "  Contrast:          %u\n"
            "  StrokeVariation:   %u\n"
            "  ArmStyle:          %u\n"
            "  Letterform:        %u\n"
            "  Midline:           %u\n"
            "  XHeight:           %u\n",
            panose[0],
            panose[1],
            panose[2],
            panose[3],
            panose[4],
            panose[5],
            panose[6],
            panose[7],
            panose[8],
            panose[9]);
    }

    static bool OS2UnicodeRangeBitSet(const OS2Table& table, u32 bit) {
        if(bit < 32) {
            return (table.unicodeRange1 & (1u << bit)) != 0;
        }

        if(bit < 64) {
            return (table.unicodeRange2 & (1u << (bit - 32))) != 0;
        }

        if(bit < 96) {
            return (table.unicodeRange3 & (1u << (bit - 64))) != 0;
        }

        if(bit < 128) {
            return (table.unicodeRange4 & (1u << (bit - 96))) != 0;
        }

        return false;
    }

    static void DumpOS2UnicodeRanges(const OS2Table& table) {
        std::printf("\nUnicode Coverage\n");
        std::printf("----------------\n");

        bool found = false;

        for(u32 bit = 0; bit < 128; ++bit) {
            if(!OS2UnicodeRangeBitSet(table, bit)) {
                continue;
            }

            const char* name = kOS2UnicodeRangeNames[bit];

            if(name != nullptr) {
                std::printf("  - Bit %3u: %s\n", bit, name);
            }
            else {
                std::printf("  - Bit %3u: Reserved\n", bit);
            }

            found = true;
        }

        if(!found) {
            std::printf("  None reported.\n");
        }
    }

    static bool OS2CodePageRangeBitSet(const OS2Table& table, u32 bit) {
        if(bit < 32) {
            return (table.codePageRange1 & (1u << bit)) != 0;
        }

        if(bit < 64) {
            return (table.codePageRange2 & (1u << (bit - 32))) != 0;
        }

        return false;
    }

    static void DumpOS2CodePageRanges(const OS2Table& table) {
        std::printf("\nDecoded Code Page Coverage\n");
        std::printf("--------------------------\n");

        bool found = false;

        for(u32 bit = 0; bit < 64; ++bit) {
            if(!OS2CodePageRangeBitSet(table, bit)) {
                continue;
            }

            const char* name = kOS2CodePageRangeNames[bit];

            if(name != nullptr) {
                std::printf("- Bit %2u: %s\n", bit, name);
            }
            else {
                std::printf("- Bit %2u: Reserved\n", bit);
            }

            found = true;
        }

        if(!found) {
            std::printf("None reported.\n");
        }
    }

    // ------------------------------------------------------------
    // Table Dumps
    // ------------------------------------------------------------

    static void DumpSummary(const FontFile& fontFile, const ParseResult& result) {
        const OffsetTable& offset = result.offsetTable;
        const HeadTable& head = result.font.head;
        const MaxpTable& maxp = result.font.maxp;
        const HheaTable& hhea = result.font.hhea;
        const OS2Table& os2 = result.font.os2;
        const CmapTable& cmap = result.font.cmap;

        std::printf("\nFont Summary\n");
        std::printf("----------------------------------\n");

        std::printf(
            "File Size:           %llu bytes\n"
            "Font Type:           %s\n"
            "Scaler Type:         0x%08X\n"
            "Table Count:         %u\n"
            "Glyph Count:         %u\n"
            "Units Per Em:        %u\n"
            "Font Bounds:         (%d, %d) to (%d, %d)\n"
            "HHEA Ascender:       %d\n"
            "HHEA Descender:      %d\n"
            "HHEA Line Gap:       %d\n"
            "CMAP Format:         %u\n"
            "CMAP Mappings:       %llu\n",
            static_cast<unsigned long long>(fontFile.size),
            FontType_ToString(result.type),
            offset.scalerType,
            offset.numTables,
            maxp.numGlyphs,
            head.unitsPerEm,
            head.xMin,
            head.yMin,
            head.xMax,
            head.yMax,
            hhea.ascender,
            hhea.descender,
            hhea.lineGap,
            cmap.selectedFormat,
            static_cast<unsigned long long>(cmap.mappings.size()));

        if(FindTableRecord(result, kTagOS2) != nullptr) {
            const OS2Table& os2 = result.font.os2;

            std::printf(
                "Weight Class:        %u (%s)\n"
                "Width Class:         %u (%s)\n"
                "Typo Ascender:       %d\n"
                "Typo Descender:      %d\n"
                "Typo Line Gap:       %d\n",
                os2.weightClass,
                OS2WeightClassToString(os2.weightClass),
                os2.widthClass,
                OS2WidthClassToString(os2.widthClass),
                os2.typoAscender,
                os2.typoDescender,
                os2.typoLineGap);
        }
    }
    
    static void DumpSFNTHeader(const FontFile& fontFile, const ParseResult& result) {
        const OffsetTable& table = result.offsetTable;

        std::printf("\nSFNT Header\n");
        std::printf("----------------------------------\n");

        std::printf(
            "File Size:     %llu bytes\n"
            "Type:         %s\n"
            "Scaler Type:   0x%08X\n"
            "Tables:       %u\n"
            "Search Range:  %u\n"
            "Entry Select:  %u\n"
            "Range Shift:   %u\n",
            static_cast<unsigned long long>(fontFile.size),
            FontType_ToString(result.type),
            table.scalerType,
            table.numTables,
            table.searchRange,
            table.entrySelector,
            table.rangeShift);
    } 
    
    static void DumpTableDirectory(const ParseResult& result) {
        std::printf("\nTable Directory\n");
        std::printf("----------------------------------\n");

        std::printf("%-6s %-12s %-12s %-12s\n", "Tag", "Offset", "Length", "Checksum");

        for(u32 i = 0; i < result.tableCount; ++i) {
            const TableRecord& record = result.tables[i];

            char tag[5] = {};
            FontTag_ToString(record.tag, tag);

            std::printf(
                "%-6s %-12u %-12u 0x%08X\n",
                tag,
                record.offset,
                record.length,
                record.checksum);
        }
    }

    static void DumpHeadTable(const ParseResult& result) {
        const HeadTable& table = result.font.head;

        std::printf("\nHEAD Table\n");
        std::printf("----------------------------------\n");


        std::printf(
            "Version:          %.4f\n"
            "FontRevision:     %.4f\n"
            "MagicNumber:      0x%08X\n"
            "Flags:            0x%04X\n"
            "UnitsPerEm:       %u\n"
            "Bounds:           (%d, %d) to (%d, %d)\n"
            "MacStyle:         0x%04X\n"
            "LowestRecPPEM:    %u\n"
            "DirectionHint:    %d\n"
            "IndexToLocFormat: %d (%s offsets)\n"
            "GlyphDataFormat:  %d\n",
            Fixed16_16ToDouble(table.version),
            Fixed16_16ToDouble(table.fontRevision),
            table.magicNumber,
            table.flags,
            table.unitsPerEm,
            table.xMin,
            table.yMin,
            table.xMax,
            table.yMax,
            table.macStyle,
            table.lowestRecPPEM,
            table.fontDirectionHint,
            table.indexToLocFormat,
            table.indexToLocFormat == 0 ? "16-bit" :
            table.indexToLocFormat == 1 ? "32-bit" :
            "Unknown",
            table.glyphDataFormat);
    }

    static void DumpMaxpTable(const ParseResult& result) {
        const MaxpTable& table = result.font.maxp;

        std::printf("\nMAXP Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Version:          %s\n"
            "GlyphCount:       %u\n",
            MaxpVersion_ToString(table.parsedVersion),
            table.numGlyphs);
    }

    static void DumpCmapTable(const ParseResult& result) {
        const CmapTable& table = result.font.cmap;

        const bool hasSelectedRecord = table.selectedRecordIndex < table.encodingRecords.size();

        std::printf("\nCMAP Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Version:           %u\n"
            "Encoding Records:  %llu\n",
            table.version,
            static_cast<unsigned long long>(table.encodingRecords.size()));

        if(hasSelectedRecord) {
            std::printf(
                "Selected Record:   %u\n"
                "Selected Format:   %u\n",
                table.selectedRecordIndex,
                table.selectedFormat);
        }
        else {
            std::printf(
                "Selected Record:   None\n"
                "Selected Format:   None\n");
        }

        std::printf(
            "Mappings:          %llu\n",
            static_cast<unsigned long long>(table.mappings.size()));

        std::printf("\nEncoding Records\n");
        std::printf("----------------------------------\n");

        for(u32 i = 0; i < table.encodingRecords.size(); ++i) {
            const CmapEncodingRecord& record = table.encodingRecords[i];

            std::printf(
                "%c [%2u] Platform=%u Encoding=%u "
                "Offset=%u Format=%u\n",
                i == table.selectedRecordIndex ? '*' : ' ',
                i,
                record.platformId,
                record.encodingId,
                record.offset,
                record.format);
        }
    }

    static void DumpCmapLookupTests(const ParseResult& result) {
        const CmapTable& table = result.font.cmap;

        std::printf("\nCMAP Lookup Test\n");
        std::printf("----------------------------------\n");

        if(table.selectedRecordIndex >= table.encodingRecords.size()) {
            std::printf("No selected encoding record.\n");
            return;
        }

        constexpr u32 testCodePoints[] = {
            0x0020,
            0x0041,
            0x0042,
            0x0043,
            0x0061,
            0x0062,
            0x0063
        };

        for(u32 codePoint : testCodePoints) {
            u32 glyphIndex = 0;

            if(CmapTable_FindGlyph(table, codePoint, &glyphIndex)) {
                std::printf(
                    "U+%04X -> Glyph %u\n",
                    codePoint,
                    glyphIndex);
            }
            else {
                std::printf(
                    "U+%04X -> Missing\n",
                    codePoint);
            }
        }
    }

    static void DumpHorizontalMetrics(const ParseResult& result) {
        const HheaTable& hhea = result.font.hhea;
        const HmtxTable& hmtx = result.font.hmtx;

        std::printf("\nHHEA Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Version:             %.4f\n"
            "Ascender:            %d\n"
            "Descender:           %d\n"
            "Line Gap:            %d\n"
            "Advance Width Max:   %u\n"
            "Min Left Bearing:    %d\n"
            "Min Right Bearing:   %d\n"
            "X Max Extent:        %d\n"
            "Caret Slope Rise:    %d\n"
            "Caret Slope Run:     %d\n"
            "Caret Offset:        %d\n"
            "Number Of HMetrics:  %u\n",
            Fixed16_16ToDouble(hhea.version),
            hhea.ascender,
            hhea.descender,
            hhea.lineGap,
            hhea.advanceWidthMax,
            hhea.minLeftSideBearing,
            hhea.minRightSideBearing,
            hhea.xMaxExtent,
            hhea.caretSlopeRise,
            hhea.caretSlopeRun,
            hhea.caretOffset,
            hhea.numberOfHMetrics);

        std::printf("\nHMTX Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Glyph Metrics:       %llu\n"
            "Full Metrics:        %u\n"
            "Compressed Metrics:  %u\n",
            static_cast<unsigned long long>(hmtx.metrics.size()),
            hmtx.fullMetricCount,
            hmtx.compressedMetricCount);
    }

    static void DumpVerticalMetrics(const ParseResult& result) {
        std::printf("\nVertical Metrics\n");
        std::printf("----------------------------------\n");

        if(!result.font.hasVerticalMetrics) {
            std::printf("Not present.\n");
            return;
        }

        std::printf(
            "VHEA Version:       %.4f\n",
            Fixed16_16ToDouble(result.font.vhea.version));

        std::printf(
            "AdvanceHeightMax:   %u\n"
            "NumberOfVMetrics:   %u\n"
            "GlyphMetrics:       %llu\n"
            "FullMetrics:        %u\n"
            "CompressedMetrics:  %u\n",
            result.font.vhea.advanceHeightMax,
            result.font.vhea.numberOfVMetrics,
            static_cast<unsigned long long>(result.font.vmtx.metrics.size()),
            result.font.vmtx.fullMetricCount,
            result.font.vmtx.compressedMetricCount);

        const u32 dumpCount = result.font.vmtx.metrics.size() < 10 ? static_cast<u32>(result.font.vmtx.metrics.size()) : 10u;

        std::printf("\nFirst Vertical Metrics\n");
        std::printf("----------------------------------\n");

        for(u32 glyphIndex = 0; glyphIndex < dumpCount; ++glyphIndex) {
            const VerticalMetric& metric = result.font.vmtx.metrics[glyphIndex];

            std::printf(
                "Glyph %4u  Advance=%5u  TSB=%6d\n",
                glyphIndex,
                metric.advanceHeight,
                metric.topSideBearing);
        }
    }

    static void DumpHorizontalGlyphMetrics(const ParseResult& result) {
        const HmtxTable& hmtx = result.font.hmtx;

        const u32 glyphCount = result.font.maxp.numGlyphs;
        const u32 metricCount = static_cast<u32>(hmtx.metrics.size());

        const u32 dumpCount = glyphCount < metricCount ? glyphCount : metricCount;

        const u32 firstCount = dumpCount < 10 ? dumpCount : 10u;

        std::printf("\nFirst Horizontal Metrics\n");
        std::printf("----------------------------------\n");

        for(u32 glyphIndex = 0; glyphIndex < firstCount; ++glyphIndex) {
            const HorizontalMetric& metric = hmtx.metrics[glyphIndex];

            std::printf(
                "Glyph %4u  Advance=%5u  LSB=%6d\n",
                glyphIndex,
                metric.advanceWidth,
                metric.leftSideBearing);
        }

        if(hmtx.compressedMetricCount > 0 && hmtx.fullMetricCount < dumpCount) {

            std::printf("\nHMTX Compression Boundary\n");
            std::printf("----------------------------------\n");

            const u32 firstCompressedGlyph = hmtx.fullMetricCount;

            const u32 firstGlyphToPrint = firstCompressedGlyph > 2 ? firstCompressedGlyph - 2 : 0;

            const u32 lastGlyphToPrint = dumpCount - firstCompressedGlyph > 3 ? firstCompressedGlyph + 3 : dumpCount;

            for(u32 glyphIndex = firstGlyphToPrint; glyphIndex < lastGlyphToPrint; ++glyphIndex) {

                const HorizontalMetric& metric = hmtx.metrics[glyphIndex];

                std::printf(
                    "Glyph %4u  Advance=%5u  LSB=%6d  %s\n",
                    glyphIndex,
                    metric.advanceWidth,
                    metric.leftSideBearing,
                    glyphIndex >= firstCompressedGlyph
                    ? "(compressed)"
                    : "");
            }
        }
    }

    static void DumpLocaTable(const ParseResult& result) {
        const u64 expectedEntries = static_cast<u64>(result.font.maxp.numGlyphs) + 1ull;
        const u64 parsedEntries = result.loca.offsets.size();

        const i16 locaFormat = result.font.head.indexToLocFormat;
        const u64 entrySize = locaFormat == 0 ? 2ull : locaFormat == 1 ? 4ull : 0ull;

        const u64 expectedSize = expectedEntries * entrySize;
        const u64 parsedSize = parsedEntries * entrySize;

        const TableRecord* record = FindTableRecord(result, kTagLoca);

        std::printf("\nLOCA Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Expected Entries:  %llu\n"
            "Parsed Entries:    %llu\n"
            "Entry Size:        %llu bytes\n"
            "Expected Size:     %llu bytes\n"
            "Parsed Size:       %llu bytes\n",
            static_cast<unsigned long long>(expectedEntries),
            static_cast<unsigned long long>(parsedEntries),
            static_cast<unsigned long long>(entrySize),
            static_cast<unsigned long long>(expectedSize),
            static_cast<unsigned long long>(parsedSize));

        if(record != nullptr) {
            std::printf(
                "Actual Size:       %u bytes\n",
                record->length);
        }

        if(expectedEntries != parsedEntries) {
            std::printf("WARNING: LOCA entry count mismatch!\n");
        }

        if(record != nullptr && expectedSize != record->length) {
            std::printf("WARNING: LOCA table size mismatch!\n");
        }
    }

    static void DumpLocaGlyphRanges(const ParseResult& result) {
        const u64 entryCount = result.loca.offsets.size();

        const u32 offsetCount = entryCount < 16 ? static_cast<u32>(entryCount) : 16u;

        std::printf("\nFirst Glyph Offsets\n");
        std::printf("----------------------------------\n");

        for(u32 i = 0; i < offsetCount; ++i) {
            std::printf("[%4u] %8u\n", i, result.loca.offsets[i]);
        }

        std::printf("\nFirst Glyph Ranges\n");
        std::printf("----------------------------------\n");

        const u32 glyphCount = result.font.maxp.numGlyphs;
        const u32 rangeCount = glyphCount < 16 ? glyphCount : 16u;

        for(u32 glyphIndex = 0; glyphIndex < rangeCount; ++glyphIndex) {
            u32 offset = 0;
            u32 length = 0;

            if(LocaTable_GetGlyphRange(
                result.loca,
                glyphIndex,
                &offset,
                &length)) {

                std::printf(
                    "Glyph %4u  Offset=%8u  Length=%6u\n",
                    glyphIndex,
                    offset,
                    length);
            }
        }
    }

    static void DumpGlyfTable(const ParseResult& result) {
        const GlyfTable& table = result.font.glyf;

        const u64 expectedGlyphs = result.font.maxp.numGlyphs;
        const u64 parsedHeaders = table.headers.size();
        const u64 dataFlags = table.hasData.size();

        u64 glyphsWithData = 0;
        u64 emptyGlyphs = 0;
        u64 zeroContourGlyphs = 0;

        for(u64 i = 0; i < dataFlags; ++i) {
            if(table.hasData[i] == 0) {
                ++emptyGlyphs;
                continue;
            }

            ++glyphsWithData;

            if(i < parsedHeaders && table.headers[i].numContours == 0) {
                ++zeroContourGlyphs;
            }
        }

        const TableRecord* record = FindTableRecord(result, kTagGlyf);

        std::printf("\nGLYF Table\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Expected Glyphs:     %llu\n"
            "Header Slots:        %llu\n"
            "Data Flags:          %llu\n"
            "Glyphs With Data:    %llu\n"
            "Empty Glyphs:        %llu\n"
            "Zero-Contour Glyphs: %llu\n",
            static_cast<unsigned long long>(expectedGlyphs),
            static_cast<unsigned long long>(parsedHeaders),
            static_cast<unsigned long long>(dataFlags),
            static_cast<unsigned long long>(glyphsWithData),
            static_cast<unsigned long long>(emptyGlyphs),
            static_cast<unsigned long long>(zeroContourGlyphs));

        if(record != nullptr) {
            std::printf(
                "Table Size:          %u bytes\n",
                record->length);
        }

        if(expectedGlyphs != parsedHeaders || expectedGlyphs != dataFlags) {
            std::printf("WARNING: GLYF array sizes differ from expected glyph count!\n");
        }
    }

    static void DumpGlyfHeaders(const ParseResult& result) {
        std::printf("\nFirst Glyph Headers\n");
        std::printf("----------------------------------\n");

        u32 printedGlyphs = 0;

        for(u32 glyphIndex = 0; glyphIndex < result.font.maxp.numGlyphs && printedGlyphs < 10; ++glyphIndex) {

            const GlyphHeader* header = nullptr;

            if(!GlyfTable_GetGlyphHeader(
                result.font.glyf,
                glyphIndex,
                &header)) {
                continue;
            }

            std::printf(
                "Glyph %u: Contours=%d "
                "Bounds=(%d, %d)-(%d, %d)\n",
                glyphIndex,
                header->numContours,
                header->xMin,
                header->yMin,
                header->xMax,
                header->yMax);

            ++printedGlyphs;
        }
    }

    static void DumpOS2Table(const ParseResult& result) {
        std::printf("\nOS/2 Table\n");
        std::printf("----------------------------------\n");

        if(FindTableRecord(result, kTagOS2) == nullptr) {
            std::printf("Not present.\n");
            return;
        }

        const OS2Table& table = result.font.os2;

        std::printf(
            "Version:              %u\n"
            "Average Char Width:     %d\n"
            "Weight Class:         %u (%s)\n"
            "Width Class:          %u (%s)\n",
            table.version,
            table.averageCharWidth,
            table.weightClass,
            OS2WeightClassToString(table.weightClass),
            table.widthClass,
            OS2WidthClassToString(table.widthClass));

        DumpOS2TypeFlags(table.typeFlags);

        std::printf("\nScript Metrics\n");
        std::printf("----------------------------------\n");

        std::printf(
            "SubscriptSize:        (%d, %d)\n"
            "SubscriptOffset:      (%d, %d)\n"
            "SuperscriptSize:      (%d, %d)\n"
            "SuperscriptOffset:    (%d, %d)\n"
            "StrikeoutSize:        %d\n"
            "StrikeoutPosition:    %d\n",
            table.subscriptXSize,
            table.subscriptYSize,
            table.subscriptXOffset,
            table.subscriptYOffset,
            table.superscriptXSize,
            table.superscriptYSize,
            table.superscriptXOffset,
            table.superscriptYOffset,
            table.strikeoutSize,
            table.strikeoutPosition);

        std::printf("\nClassification\n");
        std::printf("----------------------------------\n");

        const u16 familyValue = static_cast<u16>(table.familyClass);
        const u8 familyClass = static_cast<u8>(familyValue >> 8);
        const u8 familySubclass = static_cast<u8>(familyValue & 0xFF);

        std::printf(
            "FamilyClass:          %d (%s)\n"
            "FamilySubclass:       %u\n\n",
            table.familyClass,
            OS2FamilyClassToString(familyClass),
            familySubclass);

        DumpOS2Panose(table.panose);

        std::printf("\nIdentification / Style\n");
        std::printf("----------------------------------\n");

        std::printf(
            "VendorID:             '%c%c%c%c'\n",
            table.vendorId[0],
            table.vendorId[1],
            table.vendorId[2],
            table.vendorId[3]);

        DumpOS2SelectionFlags(table.version, table.selectionFlags);

        std::printf("\nCharacter Coverage\n");
        std::printf("----------------------------------\n");

        std::printf(
            "FirstCharIndex:       U+%04X\n"
            "LastCharIndex:        U+%04X\n"
            "UnicodeRange1:        0x%08X\n"
            "UnicodeRange2:        0x%08X\n"
            "UnicodeRange3:        0x%08X\n"
            "UnicodeRange4:        0x%08X\n",
            table.firstCharIndex,
            table.lastCharIndex,
            table.unicodeRange1,
            table.unicodeRange2,
            table.unicodeRange3,
            table.unicodeRange4);

        DumpOS2UnicodeRanges(table);

        std::printf("\nLayout Metrics\n");
        std::printf("----------------------------------\n");

        std::printf(
            "TypoAscender:         %d\n"
            "TypoDescender:        %d\n"
            "TypoLineGap:          %d\n"
            "WinAscent:            %u\n"
            "WinDescent:           %u\n",
            table.typoAscender,
            table.typoDescender,
            table.typoLineGap,
            table.winAscent,
            table.winDescent);

        if(table.version >= 1) {
            std::printf("\nCode Page Coverage\n");
            std::printf("----------------------------------\n");

            std::printf(
                "CodePageRange1:      0x%08X\n"
                "CodePageRange2:      0x%08X\n",
                table.codePageRange1,
                table.codePageRange2);

            DumpOS2CodePageRanges(table);
        }

        if(table.version >= 2) {
            std::printf("\nExtended Metrics\n");
            std::printf("----------------------------------\n");

            std::printf(
                "XHeight:             %d\n"
                "CapHeight:           %d\n"
                "DefaultChar:         %u\n"
                "BreakChar:           %u\n"
                "MaxContext:          %u\n",
                table.xHeight,
                table.capHeight,
                table.defaultChar,
                table.breakChar,
                table.maxContext);
        }

        if(table.version >= 5) {
            // Optical point sizes are stored in twentieths of a point.
            const f32 lowerPointSize = static_cast<f32>(table.lowerOpticalPointSize) / 20.0f;
            const f32 upperPointSize = static_cast<f32>(table.upperOpticalPointSize) / 20.0f;

            std::printf("\nOptical Size Range\n");
            std::printf("----------------------------------\n");

            std::printf(
                "LowerPointSizeRaw:   %u\n"
                "UpperPointSizeRaw:   %u\n"
                "LowerPointSize:      %.2f pt\n"
                "UpperPointSize:      %.2f pt\n",
                table.lowerOpticalPointSize,
                table.upperOpticalPointSize,
                lowerPointSize,
                upperPointSize);
        }
    }

    static void DumpGdefTable(const ParseResult& result) {
        std::printf("\nGDEF Table\n");
        std::printf("----------------------------------\n");

        if(!result.font.layout.hasGdef) {
            std::printf("Not present.\n");
            return;
        }

        const GdefTable& table = result.font.layout.gdef;

        std::printf(
            "Version:              %u.%u\n"
            "Glyph ClassDef:       %s\n"
            "Attach List:          %s\n"
            "MarkAttachClassDef:   %s\n",
            table.majorVersion,
            table.minorVersion,
            table.hasGlyphClassDef ? "Present" : "Not present",
            table.hasAttachList ? "Present" : "Not present",
            table.hasMarkAttachClassDef ? "Present" : "Not present");
    }

    static void DumpGdefGlyphClasses(const ParseResult& result) {
        if(!result.font.layout.hasGdef) {
            return;
        }

        const GdefTable& table = result.font.layout.gdef;

        if(!table.hasGlyphClassDef) {
            return;
        }

        u32 classCounts[6] = {};

        for(const GlyphClassRecord& record : table.glyphClassDef.classes) {
            if(record.classId <= 4) {
                ++classCounts[record.classId];
            }
            else {
                ++classCounts[5];
            }
        }

        const u64 explicitRecords = table.glyphClassDef.classes.size();
        const u64 totalGlyphs = result.font.maxp.numGlyphs;

        const u64 implicitUnclassified = totalGlyphs >= explicitRecords ? totalGlyphs - explicitRecords : 0;

        std::printf("\nGlyph Classes\n");
        std::printf("----------------------------------\n");

        std::printf(
            "Explicit Records:         %llu\n"
            "Explicit Class 0:         %u\n"
            "Implicit Unclassified:    %llu\n"
            "Base Glyphs:              %u\n"
            "Ligature Glyphs:          %u\n"
            "Mark Glyphs:              %u\n"
            "Component Glyphs:         %u\n"
            "Unknown Classes:          %u\n",
            static_cast<unsigned long long>(explicitRecords),
            classCounts[0],
            static_cast<unsigned long long>(implicitUnclassified),
            classCounts[1],
            classCounts[2],
            classCounts[3],
            classCounts[4],
            classCounts[5]);
    }

    static void DumpGdefClassRecords(const ParseResult& result) {
        if(!result.font.layout.hasGdef) {
            return;
        }

        const GdefTable& table = result.font.layout.gdef;

        if(table.hasGlyphClassDef) {
            std::printf("\nFirst Glyph Class Records\n");
            std::printf("----------------------------------\n");

            const u64 dumpCount = table.glyphClassDef.classes.size() < 16 ? table.glyphClassDef.classes.size() : 16ull;

            static constexpr const char* classNames[] = {
                "Unclassified",
                "Base",
                "Ligature",
                "Mark",
                "Component"
            };

            for(u64 index = 0; index < dumpCount; ++index) {
                const GlyphClassRecord& record =
                    table.glyphClassDef.classes[index];

                const char* className = record.classId <= 4 ? classNames[record.classId] : "Unknown";

                std::printf(
                    "Glyph %5u  Class=%u (%s)\n",
                    record.glyphId,
                    record.classId,
                    className);
            }
        }

        if(table.hasMarkAttachClassDef) {
            std::printf("\nMark Attachment Classes\n");
            std::printf("----------------------------------\n");

            std::printf(
                "Records:              %llu\n",
                static_cast<unsigned long long>(table.markAttachClassDef.classes.size()));

            const u64 dumpCount = table.markAttachClassDef.classes.size() < 16 ? table.markAttachClassDef.classes.size() : 16ull;

            for(u64 index = 0; index < dumpCount; ++index) {
                const GlyphClassRecord& record = table.markAttachClassDef.classes[index];

                std::printf(
                    "Glyph %5u  AttachmentClass=%u\n",
                    record.glyphId,
                    record.classId);
            }
        }
    }

    static void DumpGsubTable(const ParseResult& result) {
        std::printf("\nGSUB Table\n");
        std::printf("----------------------------------\n");

        if(!result.font.layout.hasGsub) {
            std::printf("Not present.\n");
            return;
        }

        const GsubTable& table = result.font.layout.gsub;

        std::printf(
            "Version:              %u.%u\n"
            "Scripts:              %llu\n"
            "Features:             %llu\n"
            "Lookups:              %llu\n",
            table.majorVersion,
            table.minorVersion,
            static_cast<unsigned long long>(table.scriptList.scripts.size()),
            static_cast<unsigned long long>(table.featureList.features.size()),
            static_cast<unsigned long long>(table.lookupList.lookups.size()));
    }

    static void DumpGsubFeatures(const ParseResult& result) {
        if(!result.font.layout.hasGsub) {
            return;
        }

        const GsubTable& table = result.font.layout.gsub;

        std::printf("\nFeatures\n");
        std::printf("----------------------------------\n");

        for(u32 featureIndex = 0; featureIndex < table.featureList.features.size(); ++featureIndex) {

            const FeatureRecord& record = table.featureList.features[featureIndex];

            char tag[5] = {};
            FontTag_ToString(record.tag, tag);

            std::printf(
                "[%3u] '%s'  Lookups:",
                featureIndex,
                tag);

            if(record.feature.lookupListIndexes.empty()) {
                std::printf(" None");
            }
            else {
                for(u32 lookupIndex = 0; lookupIndex < record.feature.lookupListIndexes.size(); ++lookupIndex) {

                    std::printf(
                        " %u",
                        record.feature.lookupListIndexes[lookupIndex]);
                }
            }

            if(record.feature.featureParamsOffset != 0) {
                std::printf("  ParamsOffset=%u", record.feature.featureParamsOffset);
            }

            std::printf("\n");
        }
    }

    static void DumpGsubLookups(const ParseResult& result) {
        if(!result.font.layout.hasGsub) {
            return;
        }

        const GsubTable& table = result.font.layout.gsub;

        std::printf("\nLookups\n");
        std::printf("----------------------------------\n");

        for(u32 lookupIndex = 0; lookupIndex < table.lookupList.lookups.size(); ++lookupIndex) {

            const LookupTable& lookup = table.lookupList.lookups[lookupIndex];

            if(lookup.lookupType == 7) {
                std::printf(
                    "[%3u] Type=7 (Extension Substitution)"
                    " -> Type=%u (%s)  "
                    "Flags=0x%04X  Subtables=%llu",
                    lookupIndex,
                    lookup.resolvedLookupType,
                    GsubLookupTypeToString(lookup.resolvedLookupType),
                    lookup.lookupFlag,
                    static_cast<unsigned long long>(lookup.subTableOffsets.size()));
            }
            else {
                std::printf(
                    "[%3u] Type=%u (%s)  "
                    "Flags=0x%04X  Subtables=%llu",
                    lookupIndex,
                    lookup.lookupType,
                    GsubLookupTypeToString(lookup.lookupType),
                    lookup.lookupFlag,
                    static_cast<unsigned long long>(lookup.subTableOffsets.size()));
            }

            if(lookup.hasMarkFilteringSet) {
                std::printf("  MarkFilteringSet=%u", lookup.markFilteringSet);
            }

            std::printf("\n");

            DumpLookupFlags(lookup);
        }
    }

    static void DumpGsubScripts(const ParseResult& result) {
        if(!result.font.layout.hasGsub) {
            return;
        }

        const GsubTable& table = result.font.layout.gsub;

        std::printf("\nScripts / Languages\n");
        std::printf("----------------------------------\n");

        for(u32 scriptIndex = 0; scriptIndex < table.scriptList.scripts.size(); ++scriptIndex) {

            const ScriptRecord& scriptRecord = table.scriptList.scripts[scriptIndex];

            char scriptTag[5] = {};
            FontTag_ToString(scriptRecord.tag, scriptTag);

            const ScriptTable& script = scriptRecord.script;

            std::printf("\nScript '%s'\n", scriptTag);

            if(script.hasDefaultLangSys) {
                std::printf("  DefaultLangSys: Present\n");

                DumpLangSysFeatures(script.defaultLangSys, table.featureList, "    ");
            }
            else {
                std::printf("  DefaultLangSys: Not present\n");
            }

            std::printf("  Languages: %llu\n", static_cast<unsigned long long>(script.languages.size()));

            for(u32 languageIndex = 0; languageIndex < script.languages.size(); ++languageIndex) {

                const LangSysRecord& language = script.languages[languageIndex];

                char languageTag[5] = {};
                FontTag_ToString(language.tag, languageTag);

                std::printf("    Language '%s'\n", languageTag);
                DumpLangSysFeatures(language.langSys, table.featureList, "      ");
            }
        }
    }

    // ------------------------------------------------------------
    // Entry Point
    // ------------------------------------------------------------

    void DumpParseResult(const FontFile& fontFile, const ParseResult& result, ParseDumpFlags flags) {
        if(flags == PARSE_DUMP_NONE)
            return;

        std::printf("\n========== PARSE REPORT ==========\n");

        if(flags & PARSE_DUMP_SUMMARY) {
            DumpSummary(fontFile, result);
        }

        if(flags & PARSE_DUMP_TABLES) {
            DumpSFNTHeader(fontFile, result);
            DumpTableDirectory(result);
        }

        if(flags & PARSE_DUMP_METRICS) {
            DumpHeadTable(result);
            DumpMaxpTable(result);
            DumpHorizontalMetrics(result);
            DumpVerticalMetrics(result);
            DumpOS2Table(result);
        }

        if(flags & PARSE_DUMP_CMAP) {
            DumpCmapTable(result);
            DumpCmapLookupTests(result);
        }

        if(flags & PARSE_DUMP_GLYPHS) {
            DumpHorizontalGlyphMetrics(result);

            DumpLocaTable(result);
            DumpLocaGlyphRanges(result);

            DumpGlyfTable(result);
            DumpGlyfHeaders(result);
        }

        if(flags & PARSE_DUMP_GDEF) {
            DumpGdefTable(result);
            DumpGdefGlyphClasses(result);
        }

        if((flags & PARSE_DUMP_GDEF) &&
            (flags & PARSE_DUMP_GLYPHS)) {
            DumpGdefClassRecords(result);
        }

        if(flags & PARSE_DUMP_GSUB) {
            DumpGsubTable(result);
        }

        if((flags & PARSE_DUMP_GSUB) &&
            (flags & PARSE_DUMP_GSUB_RULES) &&
            result.font.layout.hasGsub) {
            DumpGsubFeatures(result);
            DumpGsubLookups(result);
            DumpGsubScripts(result);
        }

        std::printf("\n========== END PARSE REPORT ==========\n");
    }

}