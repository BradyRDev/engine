#include <tool_core/tool_cmd_line.h>

#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace Tool {

    bool ToolCmdLine::HasOption(const char* option) const {
        if(option == nullptr) {
            return false;
        }

        for(int i = 0; i < optionCount; ++i) {
            if(strcmp(options[i], option) == 0) {
                return true;
            }
        }

        return false;
    }

    const char* ToolCmdLine::GetOptionValue(const char* option) const {
        if(option == nullptr) {
            return nullptr;
        }

        for(int i = 0; i < optionCount - 1; ++i) {
            if(strcmp(options[i], option) == 0) {
                return options[i + 1];
            }
        }

        return nullptr;
    }

    bool ToolCmdLine::GetOptionInt(const char* option, int* outValue) const {
        if(outValue == nullptr) {
            return false;
        }

        const char* value = GetOptionValue(option);

        if(value == nullptr) {
            return false;
        }

        char* end = nullptr;
        long result = std::strtol(value, &end, 10);

        // No characters parsed.
        if(end == value || *end != '\0') {
            return false;
        }

        *outValue = static_cast<int>(result);
        return true;
    }

    bool ToolCmdLine::GetOptionUInt(const char* option, unsigned int* outValue) const {
        if(outValue == nullptr) {
            return false;
        }

        const char* value = GetOptionValue(option);

        if(value == nullptr) {
            return false;
        }

        char* end = nullptr;
        unsigned long result = std::strtoul(value, &end, 10);

        if(end == value || *end != '\0') {
            return false;
        }

        *outValue = static_cast<unsigned int>(result);
        return true;
    }

    bool ToolCmdLine::GetOptionFloat(const char* option, float* outValue) const {
        if(outValue == nullptr) {
            return false;
        }

        const char* value = GetOptionValue(option);

        if(value == nullptr) {
            return false;
        }

        char* end = nullptr;
        float result = std::strtof(value, &end);

        if(end == value || *end != '\0') {
            return false;
        }

        *outValue = result;
        return true;
    }

    bool ToolCmdLine_Create(ToolCmdLine* outCmdLine, int argc, char** argv) {
        if(outCmdLine == nullptr) {
            return false;
        }

        *outCmdLine = {};

        //
        // Expected:
        //
        // wm_assetc <compiler> <input> <output> [options...]
        //

        if(argc < 4) {
            return false;
        }

        outCmdLine->compilerName = argv[1];
        outCmdLine->inputPath = argv[2];
        outCmdLine->outputPath = argv[3];

        outCmdLine->optionCount = argc - 4;
        outCmdLine->options = argv + 4;

        return true;
    }

    void ToolCmdLine_PrintUsage() {
        printf("\n");
        printf("Usage:\n");
        printf("    wm_assetc <compiler> <input> <output> [options]\n");
        printf("\n");
        printf("Examples:\n");
        printf("    wm_assetc font arial.ttf arial.wmfont --size 32\n");
        printf("\n");
    }
}