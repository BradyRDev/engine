#ifndef TOOL_CLI_H_
#define TOOL_CLI_H_

namespace Tool {

    struct ToolCmdLine {
        const char* compilerName = nullptr;

        const char* inputPath = nullptr;
        const char* outputPath = nullptr;

        int optionCount = 0;
        char** options = nullptr;

        bool HasOption(const char* option) const;
        const char* GetOptionValue(const char* option) const;

        bool GetOptionInt(const char* option, int* outValue) const;
        bool GetOptionUInt(const char* option, unsigned int* outValue) const;
        bool GetOptionFloat(const char* option, float* outValue) const;
    };

    bool ToolCmdLine_Create(ToolCmdLine* outCmdLine, int argc, char** argv);

    void ToolCmdLine_PrintUsage();
}

#endif