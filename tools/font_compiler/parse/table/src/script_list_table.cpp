#include "script_list_table.h"

#include <font_endian.h>

namespace Font {

    static bool LangSysTable_Parse(const u8* tableData, u32 tableSize, LangSysTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        static constexpr u32 kHeaderSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font LangSys error: table is too small.\n");
            return false;
        }

        const u16 lookupOrderOffset = ReadBigEndian16(tableData + 0);
        const u16 requiredFeatureIndex = ReadBigEndian16(tableData + 2);
        const u16 featureIndexCount = ReadBigEndian16(tableData + 4);

        if(lookupOrderOffset != 0) {
            std::printf("Font LangSys error: lookupOrderOffset must be zero.\n");
            return false;
        }

        const u64 requiredSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(featureIndexCount) * 2ull;

        if(requiredSize > tableSize) {
            std::printf("Font LangSys error: feature index array extends beyond table bounds.\n");
            return false;
        }

        LangSysTable table = {};

        table.requiredFeatureIndex = requiredFeatureIndex;
        table.featureIndexes.resize(featureIndexCount);

        for(u32 index = 0; index < featureIndexCount; ++index) {
            table.featureIndexes[index] = ReadBigEndian16(tableData + kHeaderSize + index * 2u);
        }

        *outTable = std::move(table);
        return true;
    }

    static bool ScriptTable_Parse(const u8* tableData, u32 tableSize, ScriptTable* outTable) {
        if(tableData == nullptr || outTable == nullptr) {
            return false;
        }

        *outTable = {};

        static constexpr u32 kHeaderSize = 4;
        static constexpr u32 kLangSysRecordSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font ScriptTable error: table is too small.\n");
            return false;
        }

        const u16 defaultLangSysOffset = ReadBigEndian16(tableData + 0);
        const u16 langSysCount = ReadBigEndian16(tableData + 2);

        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(langSysCount) * kLangSysRecordSize;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font ScriptTable error: LangSysRecord array extends beyond table bounds.\n");
            return false;
        }

        ScriptTable table = {};

        // ------------------------------------------------------------
        // DefaultLangSys
        // ------------------------------------------------------------

        if(defaultLangSysOffset != 0) {
            if(defaultLangSysOffset >= tableSize) {
                std::printf("Font ScriptTable error: DefaultLangSys offset lies outside table bounds.\n");
                return false;
            }

            if(!LangSysTable_Parse(tableData + defaultLangSysOffset, tableSize - defaultLangSysOffset, &table.defaultLangSys)) {
                std::printf("Font ScriptTable error: failed to parse DefaultLangSys.\n");
                return false;
            }

            table.hasDefaultLangSys = true;
        }

        // ------------------------------------------------------------
        // Explicit language systems
        // ------------------------------------------------------------

        table.languages.resize(langSysCount);

        u32 previousTag = 0;
        bool hasPreviousTag = false;

        for(u32 index = 0; index < langSysCount; ++index) {
            const u8* recordData = tableData + kHeaderSize + index * kLangSysRecordSize;

            const u32 tag = ReadBigEndian32(recordData + 0);
            const u16 langSysOffset = ReadBigEndian16(recordData + 4);

            if(hasPreviousTag && tag <= previousTag) {
                std::printf("Font ScriptTable error: LangSys records are not strictly ordered by tag.\n");
                return false;
            }

            if(langSysOffset == 0 || langSysOffset >= tableSize) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf(
                    "Font ScriptTable error: language '%s' has invalid LangSys offset %u.\n",
                    tagString,
                    langSysOffset);

                return false;
            }

            LangSysRecord& record = table.languages[index];
            record.tag = tag;

            if(!LangSysTable_Parse(tableData + langSysOffset, tableSize - langSysOffset, &record.langSys)) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf("Font ScriptTable error: failed to parse language '%s'.\n", tagString);
                return false;
            }

            previousTag = tag;
            hasPreviousTag = true;
        }

        *outTable = std::move(table);
        return true;
    }

    bool ScriptList_Parse(const u8* tableData, u32 tableSize, ScriptList* outList) {
        if(tableData == nullptr || outList == nullptr) {
            return false;
        }

        *outList = {};

        static constexpr u32 kHeaderSize = 2;
        static constexpr u32 kScriptRecordSize = 6;

        if(tableSize < kHeaderSize) {
            std::printf("Font ScriptList error: table is too small.\n");
            return false;
        }

        const u16 scriptCount = ReadBigEndian16(tableData + 0);
        const u64 requiredHeaderSize = static_cast<u64>(kHeaderSize) + static_cast<u64>(scriptCount) * kScriptRecordSize;

        if(requiredHeaderSize > tableSize) {
            std::printf("Font ScriptList error: ScriptRecord array extends beyond table bounds.\n");
            return false;
        }

        ScriptList list = {};

        list.scripts.resize(scriptCount);

        u32 previousTag = 0;
        bool hasPreviousTag = false;

        for(u32 index = 0; index < scriptCount; ++index) {
            const u8* recordData = tableData + kHeaderSize + index * kScriptRecordSize;

            const u32 tag = ReadBigEndian32(recordData + 0);
            const u16 scriptOffset = ReadBigEndian16(recordData + 4);

            if(hasPreviousTag && tag <= previousTag) {
                std::printf("Font ScriptList error: Script records are not strictly ordered by tag.\n");
                return false;
            }

            if(scriptOffset == 0 || scriptOffset >= tableSize) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf(
                    "Font ScriptList error: script '%s' has invalid offset %u.\n",
                    tagString,
                    scriptOffset);

                return false;
            }

            ScriptRecord& record = list.scripts[index];

            record.tag = tag;

            if(!ScriptTable_Parse(tableData + scriptOffset, tableSize - scriptOffset, &record.script)) {
                char tagString[5] = {};

                FontTag_ToString(tag, tagString);

                std::printf(
                    "Font ScriptList error: failed to parse script '%s'.\n",
                    tagString);

                return false;
            }

            previousTag = tag;
            hasPreviousTag = true;
        }

        *outList = std::move(list);
        return true;
    }

}