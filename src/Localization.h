#pragma once
#include "ComplexParser.h"
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifdef APIENTRY
#undef APIENTRY
#endif
#include <windows.h>
#endif

inline constexpr const char* kAppVersion = "2.1";

enum class Language {
    ZH,
    EN
};

struct UiStrings {
    const char* appName;
    const char* langButton;
    const char* aboutButton;
    const char* aboutDialogTitle;
    const char* appSummary;
    const char* aboutDownloads;
    const char* aboutWebTools;
    const char* aboutContact;
    const char* copyButton;
    const char* copiedButton;
    const char* licensesButton;
    const char* licensesDialogTitle;
    const char* formulaPanelTitle;
    const char* formulaPrompt;
    const char* syntaxHint;
    const char* detectorPanelTitle;
    const char* previousFormula;
    const char* probeHint;
    const char* undefinedValue;
    const char* invalidColor;
    const char* precisionLimit;
    const char* renderModePanelTitle;
    const char* modePolar;
    const char* modeCartesian;
    const char* polarParams;
    const char* showContours;
    const char* cartesianParams;
    const char* styleSine;
    const char* styleLinear;
    const char* enableBlueSign;
    const char* resetView;
    const char* legendPolarTitle;
    const char* legendCartesianTitle;
    const char* brightnessModulus;
    const char* hueArgument;
    const char* hueRed;
    const char* hueCyan;
    const char* hueGreen;
    const char* huePurple;
    const char* sineFormulaR;
    const char* sineFormulaG;
    const char* linearFormulaR;
    const char* linearFormulaG;
    const char* blueChannelLabel;
    const char* shaderLoadError;
};

inline constexpr UiStrings kStringsZH = {
    "复变函数可视化计算器",
    "中文 / EN",
    "关于软件",
    "关于本软件###AboutModal",
    "基于 GPU 实时渲染的复变函数可视化工具。",
    "软件发布",
    "在线工具",
    "联系邮箱",
    "复制",
    "已复制",
    "开源许可证",
    "开源许可证###LicensesModal",
    "函数配置与预设",
    "输入函数表达式 f(z) =",
    "支持: z, i, pi, e, +-*/^, 负号, sin/cos/tan/exp/ln/sqrt/abs/conj 等",
    "指针位置",
    "画面与探针沿用上一次有效公式",
    "将鼠标移到画布上查看数值",
    "未定义或超出范围",
    "深灰色表示未定义或超出计算范围",
    "已达到当前显卡在此位置的缩放精度上限",
    "渲染模式",
    "极坐标###RadioPolar",
    "直角坐标###RadioCartesian",
    "极坐标参数:",
    "显示模等高线###CheckContours",
    "直角坐标参数:",
    "正弦波###RadioSine",
    "线性折叠###RadioLinear",
    "启用蓝色象限指示分量###CheckBlueSign",
    "重置视图###BtnResetView",
    "图例 (极坐标)",
    "图例 (直角坐标)",
    "明暗 = 模长 |f(z)|",
    "色相 = 辐角 arg",
    "红: 0 (正实轴)",
    "青: π (负实轴)",
    "绿: π/2 (正虚轴)",
    "紫: -π/2 (负虚轴)",
    "R = 255 · [1 - sin(|π · Re(f(z))|)] / 2",
    "G = 255 · [1 - sin(|π · Im(f(z))|)] / 2",
    "R = |128 · Re(f(z))| mod 256",
    "G = |128 · Im(f(z))| mod 256",
    "B 通道象限指示:",
    "无法加载着色器文件，请确认 shaders 目录与程序同级。"
};

inline constexpr UiStrings kStringsEN = {
    "Complex Function Visualizer",
    "中文 / EN",
    "About",
    "About###AboutModal",
    "Real-time GPU complex function visualizer.",
    "Downloads",
    "Web Tools",
    "Contact",
    "Copy",
    "Copied",
    "Open Source Licenses",
    "Open Source Licenses###LicensesModal",
    "Function Config & Presets",
    "Expression f(z) =",
    "Supports: z, i, pi, e, +-*/^, unary -, sin/cos/tan/exp/ln/sqrt/abs/conj",
    "Cursor Inspector",
    "Plot and probe use the last valid formula",
    "Move the cursor onto the plot to inspect values",
    "Undefined or out of range",
    "Dark gray means undefined or out of range",
    "Zoom limited by GPU precision at this location",
    "Rendering Mode",
    "Polar###RadioPolar",
    "Cartesian###RadioCartesian",
    "Polar Options:",
    "Show Modulus Contours###CheckContours",
    "Cartesian Options:",
    "Sine Wave###RadioSine",
    "Linear Modulo###RadioLinear",
    "Enable Blue Quadrant Indicator###CheckBlueSign",
    "Reset View###BtnResetView",
    "Legend (Polar)",
    "Legend (Cartesian)",
    "Lightness = Modulus |f(z)|",
    "Hue = Argument arg",
    "Red: 0 (+Re)",
    "Cyan: π (-Re)",
    "Green: π/2 (+Im)",
    "Purple: -π/2 (-Im)",
    "R = 255 · [1 - sin(|π · Re(f(z))|)] / 2",
    "G = 255 · [1 - sin(|π · Im(f(z))|)] / 2",
    "R = |128 · Re(f(z))| mod 256",
    "G = |128 · Im(f(z))| mod 256",
    "Blue Channel Quadrants:",
    "Failed to load shader files. Ensure the shaders folder sits next to the executable."
};

inline const UiStrings& getStrings(Language lang) {
    return lang == Language::ZH ? kStringsZH : kStringsEN;
}

inline std::string getWindowTitle(Language lang) {
    return std::string(getStrings(lang).appName) + " v" + kAppVersion;
}

inline Language detectSystemLanguage() {
#ifdef _WIN32
    LANGID langId = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(langId) == LANG_CHINESE) {
        return Language::ZH;
    }
    return Language::EN;
#else
    return Language::EN;
#endif
}

// 按当前语言格式化解析错误码与出错位置
inline std::string formatParseError(Language lang, const ParseResult& res) {
    if (res.ok) {
        return "";
    }
    size_t col = res.errorPos + 1;
    if (lang == Language::ZH) {
        switch (res.errorCode) {
        case ParseErrorCode::EmptyExpression:
            return "请输入函数表达式";
        case ParseErrorCode::UnmatchedParenthesis:
            return "第 " + std::to_string(col) + " 列附近括号不匹配";
        case ParseErrorCode::NumberOutOfRange:
            return "第 " + std::to_string(col) + " 列数值超出 GPU 支持范围";
        case ParseErrorCode::InvalidNumber:
            return "第 " + std::to_string(col) + " 列数字格式无效" + (res.token.empty() ? "" : (": " + res.token));
        case ParseErrorCode::UnknownIdentifier:
            return "第 " + std::to_string(col) + " 列未知标识符: " + res.token;
        case ParseErrorCode::MissingFunctionArgument:
            return "函数 " + res.token + " 缺少有效参数";
        case ParseErrorCode::ExpressionTooLong:
            return "表达式最长 " + std::to_string(ComplexParser::kMaxBytes) + " 字节，请缩短后重试";
        case ParseErrorCode::ExpressionTooDeep:
            return "表达式嵌套层级过深";
        case ParseErrorCode::UnexpectedToken:
        default:
            return "第 " + std::to_string(col) + " 列存在意外符号" + (res.token.empty() ? "" : (": " + res.token));
        }
    }
    switch (res.errorCode) {
    case ParseErrorCode::EmptyExpression:
        return "Expression cannot be empty";
    case ParseErrorCode::UnmatchedParenthesis:
        return "Mismatched parenthesis near column " + std::to_string(col);
    case ParseErrorCode::NumberOutOfRange:
        return "Number outside GPU range at column " + std::to_string(col);
    case ParseErrorCode::InvalidNumber:
        return "Invalid number at column " + std::to_string(col) + (res.token.empty() ? "" : (": " + res.token));
    case ParseErrorCode::UnknownIdentifier:
        return "Unknown identifier at column " + std::to_string(col) + ": " + res.token;
    case ParseErrorCode::MissingFunctionArgument:
        return "Function '" + res.token + "' requires an argument";
    case ParseErrorCode::ExpressionTooLong:
        return "Expression exceeds " + std::to_string(ComplexParser::kMaxBytes) + " bytes";
    case ParseErrorCode::ExpressionTooDeep:
        return "Expression nesting is too deep";
    case ParseErrorCode::UnexpectedToken:
    default:
        return "Unexpected token at column " + std::to_string(col) + (res.token.empty() ? "" : (": " + res.token));
    }
}

inline std::string formatShaderCompileError(Language lang, const std::string& log) {
    std::string prefix = (lang == Language::ZH) ? "着色器编译失败" : "Shader compilation failed";
    if (log.empty()) {
        return prefix;
    }
    size_t nl = log.find('\n');
    std::string firstLine = (nl == std::string::npos) ? log : log.substr(0, nl);
    return prefix + ": " + firstLine;
}
