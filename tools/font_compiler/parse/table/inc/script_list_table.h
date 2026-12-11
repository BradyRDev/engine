#ifndef FONT_SCRIPT_LIST_TABLE_H_
#define FONT_SCRIPT_LIST_TABLE_H_

#include <font_types.h>
#include <core/array.h>

namespace Font {

    struct LangSysTable {
        u16 requiredFeatureIndex = 0xFFFF;
        Container::Array<u16> featureIndexes;
    };

    struct LangSysRecord {
        u32 tag = 0;
        LangSysTable langSys = {};
    };

    struct ScriptTable {
        bool hasDefaultLangSys = false;
        LangSysTable defaultLangSys = {};

        Container::Array<LangSysRecord> languages;
    };

    struct ScriptRecord {
        u32 tag = 0;
        ScriptTable script = {};
    };

    struct ScriptList {
        Container::Array<ScriptRecord> scripts;
    };

    bool ScriptList_Parse(const u8* tableData, u32 tableSize, ScriptList* outList);
}

#endif