#pragma once

#include <array>
#include <string>
#include <vector>

namespace gChart::theme {

// Exact ECharts 6.1.0 design tokens (copied from echarts-6.1.0/src/visual/tokens.ts)
struct ColorTokens {
    std::vector<std::string> palette;
    std::string primary;
    std::string secondary;
    std::string tertiary;
    std::string quaternary;
    std::string disabled;
    std::string highlight;
    std::string border;
    std::string borderTint;
    std::string borderShade;
    std::string background;
    std::string backgroundTint;
    std::string backgroundShade;
    std::string shadow;
    std::string axisLine;
    std::string axisTick;
    std::string axisLabel;
    std::string axisSplitLine;
    std::string axisMinorSplitLine;
};

inline const ColorTokens& lightTokens() {
    static const ColorTokens kLight = {
        // ECharts 6.1.0 v6 default palette
        {
            "#5070dd", "#b6d634", "#505372", "#ff994d", "#0ca8df",
            "#ffd10a", "#fb628b", "#785db0", "#3fbe95"
        },
        "#3c3c41", // primary (neutral80)
        "#54555a", // secondary (neutral70)
        "#6d6e73", // tertiary (neutral60)
        "#86878c", // quaternary (neutral50)
        "#cfd2d7", // disabled (neutral20)
        "rgba(255,231,130,0.8)", // highlight
        "#b7b9be", // border (neutral30)
        "#cfd2d7", // borderTint (neutral20)
        "#9ea0a5", // borderShade (neutral40)
        "#f4f7fd", // background (neutral05)
        "rgba(234,237,245,0.5)", // backgroundTint
        "#e8ebf0", // backgroundShade (neutral10)
        "rgba(0,0,0,0.2)", // shadow
        "#54555a", // axisLine (neutral70)
        "#54555a", // axisTick (neutral70)
        "#54555a", // axisLabel (neutral70)
        "#dbdee4", // axisSplitLine (neutral15)
        "#f4f7fd"  // axisMinorSplitLine (neutral05)
    };
    return kLight;
}

inline const ColorTokens& darkTokens() {
    static const ColorTokens kDark = {
        {
            "#5070dd", "#b6d634", "#505372", "#ff994d", "#0ca8df",
            "#ffd10a", "#fb628b", "#785db0", "#3fbe95"
        },
        "#e8ebf0", // primary
        "#cfd2d7", // secondary
        "#aaacb2", // tertiary
        "#86878c", // quaternary
        "#48494d", // disabled
        "rgba(255,231,130,0.4)", // highlight
        "#54555a", // border
        "#3c3c41", // borderTint
        "#6d6e73", // borderShade
        "#100c2a", // background
        "rgba(255,255,255,0.06)", // backgroundTint
        "#1d1b38", // backgroundShade
        "rgba(0,0,0,0.45)", // shadow
        "#b7b9be", // axisLine
        "#b7b9be", // axisTick
        "#c3c5cb", // axisLabel
        "#303034", // axisSplitLine
        "#232328"  // axisMinorSplitLine
    };
    return kDark;
}

} // namespace gChart::theme
