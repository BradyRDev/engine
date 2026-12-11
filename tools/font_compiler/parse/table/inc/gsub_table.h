#ifndef FONT_GSUB_TABLE_H_
#define FONT_GSUB_TABLE_H_

#include <font_file.h>
#include <font_types.h>
#include <core/array.h>

#include <coverage_table.h>
#include <class_def_table.h>
#include <script_list_table.h>
#include <feature_list_table.h>
#include <lookup_list_table.h>
#include <sequence_context_table.h>

namespace Font {

    struct GsubSingleSubstitution {
        u16 inputGlyph = 0;
        u16 substituteGlyph = 0;
    };

    struct GsubSingleSubtable {
        Container::Array<GsubSingleSubstitution> substitutions;
    };

    //

    struct GsubMultipleSubstitution {
        u16 inputGlyph = 0;
        Container::Array<u16> substituteGlyphs;
    };

    struct GsubMultipleSubtable {
        Container::Array<GsubMultipleSubstitution> substitutions;
    };

    //

    struct GsubAlternateSubstitution {
        u16 inputGlyph = 0;
        Container::Array<u16> alternateGlyphs;
    };

    struct GsubAlternateSubtable {
        Container::Array<GsubAlternateSubstitution> substitutions;
    };

    //

    struct GsubLigatureSubstitution {
        Container::Array<u16> inputGlyphs;
        u16 ligatureGlyph = 0;
    };

    struct GsubLigatureSubtable {
        Container::Array<GsubLigatureSubstitution> substitutions;
    };

    //

    struct GsubContextRule {
        Container::Array<u16> inputGlyphs;
        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    struct GsubContextSubtable {
        Container::Array<GsubContextRule> rules;
    };

    //

    struct GsubContextClassRule {
        Container::Array<u16> inputClasses;
        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    struct GsubContextClassSubtable {
        ClassDefTable classDef = {};
        CoverageTable coverage = {};
        Container::Array<GsubContextClassRule> rules;
    };

    struct GsubContextCoverageSubtable {
        Container::Array<CoverageTable> inputCoverages;
        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    //

    struct GsubChainContextRule {
        Container::Array<u16> backtrackGlyphs;
        Container::Array<u16> inputGlyphs;
        Container::Array<u16> lookaheadGlyphs;
        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    struct GsubChainContextSubtable {
        Container::Array<GsubChainContextRule> rules;
    };

    struct GsubChainContextClassRule {
        Container::Array<u16> backtrackClasses;
        Container::Array<u16> inputClasses;
        Container::Array<u16> lookaheadClasses;
        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    struct GsubChainContextClassSubtable {
        CoverageTable coverage;

        ClassDefTable backtrackClassDef;
        ClassDefTable inputClassDef;
        ClassDefTable lookaheadClassDef;

        Container::Array<GsubChainContextClassRule> rules;
    };

    struct GsubChainContextCoverageSubtable {
        Container::Array<CoverageTable> backtrackCoverages;
        Container::Array<CoverageTable> inputCoverages;
        Container::Array<CoverageTable> lookaheadCoverages;

        Container::Array<SequenceLookupRecord> lookupRecords;
    };

    struct GsubReverseChainSingleSubtable {
        CoverageTable coverage;

        Container::Array<CoverageTable> backtrackCoverages;
        Container::Array<CoverageTable> lookaheadCoverages;

        Container::Array<u16> substituteGlyphIDs;
    };  

    //

    struct GsubSubtableRef {
        u16 lookupType = 0;
        u16 format = 0;
        u32 index = 0;
    };

    struct GsubLookupData {
        Container::Array<GsubSingleSubtable> singleSubtables;
        Container::Array<GsubMultipleSubtable> multipleSubtables;
        Container::Array<GsubAlternateSubtable> alternateSubtables;
        Container::Array<GsubLigatureSubtable> ligatureSubtables;

        Container::Array<GsubContextSubtable> contextSubtables;
        Container::Array<GsubContextClassSubtable> contextClassSubtables;
        Container::Array<GsubContextCoverageSubtable> contextCoverageSubtables;

        Container::Array<GsubChainContextSubtable> chainContextSubtables;
        Container::Array<GsubChainContextClassSubtable> chainContextClassSubtables;
        Container::Array<GsubChainContextCoverageSubtable> chainContextCoverageSubtables;

        Container::Array<GsubReverseChainSingleSubtable> reverseChainSingleSubtables;

        Container::Array<GsubSubtableRef> subtableOrder;
    };

    struct GsubTable {
        u16 majorVersion = 0;
        u16 minorVersion = 0;

        ScriptList scriptList = {};
        FeatureList featureList = {};
        LookupList lookupList = {};

        Container::Array<GsubLookupData> lookupData;
    };

    bool GsubTable_Parse(const FontFile& file, const TableRecord& record, u16 numGlyphs, GsubTable* outTable);
}

#endif