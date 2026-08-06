#include "vmtx_table.h"

#include "font_endian.h"

namespace Font {

    bool VmtxTable_Parse(const FontFile& file, ParseResult* result) {
        if(result == nullptr) {
            std::printf("Font vmtx error: parse result is null.\n");
            return false;
        }

        result->font.vmtx = {};

        if(!result->font.hasVerticalMetrics) {
            return true;
        }

        if(file.data == nullptr) {
            std::printf("Font vmtx error: font file has no data.\n");
            return false;
        }

        const TableRecord* vmtxRecord = FindTable(*result, kTagVmtx);

        if(vmtxRecord == nullptr) {
            std::printf("Font vmtx error: required 'vmtx' table is missing.\n");
            return false;
        }

        const u64 tableOffset = vmtxRecord->offset;
        const u64 tableLength = vmtxRecord->length;

        if(tableOffset > file.size || tableLength > file.size - tableOffset) {
            std::printf("Font vmtx error: table lies outside file bounds.\n");
            return false;
        }

        const u32 glyphCount = result->font.maxp.numGlyphs;
        const u32 fullMetricCount = result->font.vhea.numberOfVMetrics;

        if(fullMetricCount == 0 || fullMetricCount > glyphCount) {
            std::printf("Font vmtx error: invalid full metric count %u.\n", fullMetricCount);
            return false;
        }

        const u32 compressedMetricCount = glyphCount - fullMetricCount;
        const u64 expectedSize = static_cast<u64>(fullMetricCount) * 4ull + static_cast<u64>(compressedMetricCount) * 2ull;

        if(tableLength < expectedSize) {
            std::printf(
                "Font vmtx error: table is too small. Expected at least %llu bytes, found %llu bytes.\n",
                static_cast<unsigned long long>(expectedSize),
                static_cast<unsigned long long>(tableLength));

            return false;
        }

        VmtxTable table = {};

        table.metrics.resize(glyphCount);
        table.fullMetricCount = fullMetricCount;
        table.compressedMetricCount = compressedMetricCount;

        const u8* data = file.data + tableOffset;
        u64 cursor = 0;

        for(u32 glyphIndex = 0; glyphIndex < fullMetricCount; ++glyphIndex) {
            VerticalMetric metric = {};

            metric.advanceHeight = ReadBigEndian16(data + cursor);
            metric.topSideBearing = ReadSignedBigEndian16(data + cursor + 2);
            table.metrics[glyphIndex] = metric;
            cursor += 4;
        }

        const u16 repeatedAdvanceHeight = table.metrics[fullMetricCount - 1u].advanceHeight;

        for(u32 glyphIndex = fullMetricCount; glyphIndex < glyphCount; ++glyphIndex) {
            VerticalMetric metric = {};

            metric.advanceHeight = repeatedAdvanceHeight;
            metric.topSideBearing = ReadSignedBigEndian16(data + cursor);
            table.metrics[glyphIndex] = metric;
            cursor += 2;
        }

        result->font.vmtx = std::move(table);

        return true;
    }

}