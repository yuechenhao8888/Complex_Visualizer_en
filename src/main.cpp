#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include "ComplexParser.h"
#include "EmbeddedShaders.h"
#include "Localization.h"
#include "ThirdPartyLicenses.h"

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <shellapi.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <tuple>

namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct AppState {
    Language lang = Language::ZH;
    bool hasUnicodeFont = false;

    double centerX = 0.0;
    double centerY = 0.0;
    double zoom = 150.0;

    int colorMode = 0;
    int showContours = 1;
    int cartesianStyle = 0;
    int useBlueSign = 1;

    std::string formulaInput = "exp(1/z)";
    bool isValidFormula = true;
    ParseResult lastParseResult{ true, ParseErrorCode::None, 0, "" };
    bool shaderError = false;
    bool shaderMissing = false;
    std::string shaderErrorLog;

    double cachedZRe = 0.0;
    double cachedZIm = 0.0;
    bool hasProbe = false;
    bool useFp64 = false;
    bool precisionLimited = false;
    float uiScale = 1.0f;

    int pendingFrames = 3;
    bool requestOpenAbout = false;
    bool requestOpenLicenses = false;
    double copyFeedbackUntil = 0.0;
    bool isDragging = false;
    double lastMouseX = 0.0;
    double lastMouseY = 0.0;

    float sidebarWidth = 400.0f;
    float canvasX = 410.0f;
    float canvasY = 6.0f;
    float canvasWidth = 800.0f;
    float canvasHeight = 600.0f;

    ComplexParser parser;
    std::string fragTemplate;
    GLuint vertexShader = 0;
    GLuint shaderProgram = 0;
    std::uint64_t shaderGeneration = 0;

    GLuint polarBarTex = 0;
    int polarBarCachedContours = -1;
    GLuint hueWheelTex = 0;
    GLuint cartesianGridTex = 0;
    int cartesianCachedStyle = -1;
};

AppState g_app;

fs::path getExecutableDir(const char* argv0) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return fs::path(buf).parent_path();
    }
#endif
    if (argv0 && argv0[0] != '\0') {
        std::error_code ec;
        fs::path p = fs::absolute(fs::path(argv0), ec);
        if (!ec) {
            return p.parent_path();
        }
    }
    return fs::current_path();
}

fs::path locateShaderFile(const fs::path& exeDir, const std::string& filename) {
    std::vector<fs::path> candidates = {
        exeDir / "shaders" / filename,
        fs::current_path() / "shaders" / filename,
        exeDir.parent_path() / "shaders" / filename
    };
    std::error_code ec;
    for (const auto& candidate : candidates) {
        if (fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }
    return {};
}

bool readTextFile(const fs::path& path, std::string& out) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    out = ss.str();
    return true;
}

std::string getShaderInfoLog(GLuint shader) {
    GLint len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    if (len <= 1) {
        return "";
    }
    std::string log(static_cast<size_t>(len), '\0');
    glGetShaderInfoLog(shader, len, nullptr, log.data());
    while (!log.empty() && (log.back() == '\0' || log.back() == '\r' || log.back() == '\n')) {
        log.pop_back();
    }
    return log;
}

std::string getProgramInfoLog(GLuint program) {
    GLint len = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
    if (len <= 1) {
        return "";
    }
    std::string log(static_cast<size_t>(len), '\0');
    glGetProgramInfoLog(program, len, nullptr, log.data());
    while (!log.empty() && (log.back() == '\0' || log.back() == '\r' || log.back() == '\n')) {
        log.pop_back();
    }
    return log;
}

GLuint compileVertexShaderSource(const std::string& source, std::string& errLog) {
    const char* src = source.c_str();
    GLuint shader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        errLog = getShaderInfoLog(shader);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

// 用解析器生成的GLSL代码替换片元模板占位符并重新链接着色器程序
bool rebuildFragmentShader(const std::string& glslExpr) {
    if (g_app.vertexShader == 0 || g_app.fragTemplate.empty()) {
        g_app.shaderError = true;
        g_app.shaderErrorLog = "Shader template not loaded";
        return false;
    }

    std::string shaderCode = g_app.fragTemplate;
    if (g_app.useFp64) {
        shaderCode.insert(shaderCode.find('\n') + 1, "#define USE_FP64\n");
    }
    const std::string placeholder = "USER_EXPRESSION_PLACEHOLDER";
    size_t pos = shaderCode.find(placeholder);
    if (pos == std::string::npos) {
        g_app.shaderError = true;
        g_app.shaderErrorLog = "Missing expression placeholder";
        return false;
    }
    shaderCode.replace(pos, placeholder.length(), glslExpr);

    const char* src = shaderCode.c_str();
    GLuint newFrag = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(newFrag, 1, &src, nullptr);
    glCompileShader(newFrag);

    GLint ok = 0;
    glGetShaderiv(newFrag, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        g_app.shaderError = true;
        g_app.shaderErrorLog = getShaderInfoLog(newFrag);
        glDeleteShader(newFrag);
        return false;
    }

    GLuint newProg = glCreateProgram();
    glAttachShader(newProg, g_app.vertexShader);
    glAttachShader(newProg, newFrag);
    glLinkProgram(newProg);

    glGetProgramiv(newProg, GL_LINK_STATUS, &ok);
    if (!ok) {
        g_app.shaderError = true;
        g_app.shaderErrorLog = getProgramInfoLog(newProg);
        glDeleteShader(newFrag);
        glDeleteProgram(newProg);
        return false;
    }

    if (g_app.shaderProgram != 0) {
        glDeleteProgram(g_app.shaderProgram);
    }
    g_app.shaderProgram = newProg;
    ++g_app.shaderGeneration;
    glDeleteShader(newFrag);
    g_app.shaderError = false;
    g_app.shaderErrorLog.clear();
    return true;
}

void applyFormulaExpression(const std::string& expr) {
    ComplexParser candidate;
    g_app.lastParseResult = candidate.parse(expr);
    g_app.isValidFormula = false;
    if (!g_app.lastParseResult.ok) {
        g_app.shaderError = false;
        g_app.shaderErrorLog.clear();
        return;
    }
    if (rebuildFragmentShader(candidate.generateGLSL())) {
        g_app.parser = std::move(candidate);
        g_app.isValidFormula = true;
    }
}

double maxZoom(double anchorX, double anchorY, double offsetX = 0.0, double offsetY = 0.0) {
    if (g_app.useFp64) return 1e6;
    auto axisLimit = [](double anchor, double offset) {
        if (anchor == 0.0) return 1e6;
        return (4194304.0 + (anchor > 0.0 ? offset : -offset)) / std::abs(anchor);
    };
    return std::clamp(std::min(axisLimit(anchorX, offsetX), axisLimit(anchorY, offsetY)), 1.0, 1e6);
}

void scrollCallback(GLFWwindow* window, double, double yoffset) {
    g_app.pendingFrames = 3;
    if (yoffset == 0.0) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) {
        return;
    }

    double mx = 0.0;
    double my = 0.0;
    glfwGetCursorPos(window, &mx, &my);
    if (mx >= g_app.canvasX && mx <= g_app.canvasX + g_app.canvasWidth &&
        my >= g_app.canvasY && my <= g_app.canvasY + g_app.canvasHeight) {
        double dx = mx - (g_app.canvasX + g_app.canvasWidth * 0.5);
        double dy = (g_app.canvasY + g_app.canvasHeight * 0.5) - my;
        double mouseRe = g_app.centerX + dx / g_app.zoom;
        double mouseIm = g_app.centerY + dy / g_app.zoom;
        double limit = maxZoom(mouseRe, mouseIm, dx, dy);
        double zoom = std::clamp(g_app.zoom * std::pow(1.15, yoffset), 1.0, limit);
        if (std::abs(zoom - g_app.zoom) <= g_app.zoom * 1e-14) return;

        g_app.centerX = mouseRe - dx / zoom;
        g_app.centerY = mouseIm - dy / zoom;
        g_app.zoom = zoom;
    }
}

ImTextureID toImTextureID(GLuint tex) {
    return (ImTextureID)(intptr_t)tex;
}

void uploadRGBA8Texture(GLuint& tex, int width, int height, const std::vector<unsigned char>& pixels) {
    if (tex == 0) {
        glGenTextures(1, &tex);
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void ensureLegendTextures() {
    if (g_app.polarBarCachedContours != g_app.showContours) {
        constexpr int w = 256;
        constexpr int h = 24;
        std::vector<unsigned char> pixels(w * h * 4, 255);
        for (int x = 0; x < w; ++x) {
            float r = (static_cast<float>(x) / static_cast<float>(w - 1)) * 5.0f;
            float lVal = 0.0f;
            if (r > 0.0f && g_app.showContours == 1) {
                float logR = std::log(r + 1e-9f);
                float contour = 0.5f + 0.5f * std::sin(10.0f * logR);
                lVal = 0.3f + 0.4f * std::pow(r / (r + 1.0f), 0.2f) * contour;
            }
            else {
                lVal = std::min(0.9f, 0.5f * (1.0f - 1.0f / (1.0f + std::pow(r, 0.3f))) * 2.0f);
            }
            unsigned char g = static_cast<unsigned char>(std::clamp(lVal * 255.0f, 0.0f, 255.0f));
            for (int y = 0; y < h; ++y) {
                size_t idx = static_cast<size_t>((y * w + x) * 4);
                pixels[idx] = g;
                pixels[idx + 1] = g;
                pixels[idx + 2] = g;
                pixels[idx + 3] = 255;
            }
        }
        uploadRGBA8Texture(g_app.polarBarTex, w, h, pixels);
        g_app.polarBarCachedContours = g_app.showContours;
    }

    if (g_app.hueWheelTex == 0) {
        constexpr int size = 128;
        std::vector<unsigned char> pixels(size * size * 4, 0);
        float half = size * 0.5f;
        float radius = half - 2.0f;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                float dx = (x + 0.5f) - half;
                float dy = half - (y + 0.5f);
                float dist = std::sqrt(dx * dx + dy * dy);
                size_t idx = static_cast<size_t>((y * size + x) * 4);
                if (dist <= radius + 1.0f) {
                    float alpha = std::clamp(radius + 1.0f - dist, 0.0f, 1.0f);
                    float theta = std::atan2(dy, dx);
                    float hue = theta / static_cast<float>(2.0 * kPi);
                    if (hue < 0.0f) {
                        hue += 1.0f;
                    }
                    float rv = 0.0f, gv = 0.0f, bv = 0.0f;
                    ImGui::ColorConvertHSVtoRGB(hue, 1.0f, 1.0f, rv, gv, bv);
                    pixels[idx] = static_cast<unsigned char>(rv * 255.0f);
                    pixels[idx + 1] = static_cast<unsigned char>(gv * 255.0f);
                    pixels[idx + 2] = static_cast<unsigned char>(bv * 255.0f);
                    pixels[idx + 3] = static_cast<unsigned char>(alpha * 255.0f);
                }
            }
        }
        uploadRGBA8Texture(g_app.hueWheelTex, size, size, pixels);
    }

    if (g_app.cartesianCachedStyle != g_app.cartesianStyle) {
        constexpr int w = 256;
        constexpr int h = 96;
        std::vector<unsigned char> pixels(w * h * 4, 255);
        for (int y = 0; y < h; ++y) {
            float v = (static_cast<float>(y) / static_cast<float>(h - 1)) * 8.0f - 4.0f;
            for (int x = 0; x < w; ++x) {
                float u = (static_cast<float>(x) / static_cast<float>(w - 1)) * 8.0f - 4.0f;
                float r = 0.0f;
                float g = 0.0f;
                if (g_app.cartesianStyle == 0) {
                    r = 255.0f * (1.0f - std::sin(std::abs(u * static_cast<float>(kPi)))) * 0.5f;
                    g = 255.0f * (1.0f - std::sin(std::abs(v * static_cast<float>(kPi)))) * 0.5f;
                }
                else {
                    r = std::fmod(std::abs(u * 128.0f), 256.0f);
                    g = std::fmod(std::abs(v * 128.0f), 256.0f);
                }
                size_t idx = static_cast<size_t>((y * w + x) * 4);
                pixels[idx] = static_cast<unsigned char>(std::clamp(r, 0.0f, 255.0f));
                pixels[idx + 1] = static_cast<unsigned char>(std::clamp(g, 0.0f, 255.0f));
                pixels[idx + 2] = 0;
                pixels[idx + 3] = 255;
            }
        }
        uploadRGBA8Texture(g_app.cartesianGridTex, w, h, pixels);
        g_app.cartesianCachedStyle = g_app.cartesianStyle;
    }
}

void setupStyle() {
    ImGui::GetStyle() = ImGuiStyle();
    ImGui::StyleColorsLight();
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    style.WindowRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.WindowPadding = ImVec2(10.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.ScaleAllSizes(g_app.uiScale);
    style.FontScaleDpi = g_app.uiScale;
    style.SeparatorTextBorderSize = std::max(1.0f, g_app.uiScale);

    colors[ImGuiCol_WindowBg] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    colors[ImGuiCol_Border] = ImVec4(203.0f / 255.0f, 213.0f / 255.0f, 225.0f / 255.0f, 1.0f);
    colors[ImGuiCol_FrameBg] = ImVec4(248.0f / 255.0f, 250.0f / 255.0f, 252.0f / 255.0f, 1.0f);
    colors[ImGuiCol_Text] = ImVec4(15.0f / 255.0f, 23.0f / 255.0f, 42.0f / 255.0f, 1.0f);
    colors[ImGuiCol_TextDisabled] = ImVec4(71.0f / 255.0f, 85.0f / 255.0f, 105.0f / 255.0f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(67.0f / 255.0f, 56.0f / 255.0f, 202.0f / 255.0f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(79.0f / 255.0f, 70.0f / 255.0f, 229.0f / 255.0f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(55.0f / 255.0f, 48.0f / 255.0f, 163.0f / 255.0f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(241.0f / 255.0f, 245.0f / 255.0f, 249.0f / 255.0f, 1.0f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(226.0f / 255.0f, 232.0f / 255.0f, 240.0f / 255.0f, 1.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(15.0f / 255.0f, 23.0f / 255.0f, 42.0f / 255.0f, 0.35f);
    colors[ImGuiCol_Separator] = colors[ImGuiCol_Border];
    colors[ImGuiCol_CheckMark] = ImVec4(67.0f / 255.0f, 56.0f / 255.0f, 202.0f / 255.0f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(226.0f / 255.0f, 232.0f / 255.0f, 240.0f / 255.0f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(203.0f / 255.0f, 213.0f / 255.0f, 225.0f / 255.0f, 1.0f);
}

bool loadAppFont(ImGuiIO& io) {
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    builder.AddText("π∠·±∞−×↗©ö");
    static ImVector<ImWchar> glyphRanges;
    glyphRanges.clear();
    builder.BuildRanges(&glyphRanges);

    const std::vector<std::string> fontCandidates = {
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf",
        "C:\\Windows\\Fonts\\simsun.ttc",
        "/System/Library/Fonts/PingFang.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
    };

    std::error_code ec;
    for (const auto& path : fontCandidates) {
        if (fs::exists(path, ec)) {
            ImFont* font = io.Fonts->AddFontFromFileTTF(path.c_str(), 18.0f, nullptr, glyphRanges.Data);
            if (font != nullptr) {
                return true;
            }
        }
    }
    ImFontConfig config;
    config.SizePixels = 16.0f;
    io.Fonts->AddFontDefault(&config);
    return false;
}

void addOutlinedText(ImDrawList* drawList, const ImVec2& pos, const char* text) {
    const ImU32 outline = IM_COL32(0, 0, 0, 235);
    const ImU32 fill = IM_COL32(255, 255, 255, 255);
    drawList->AddText(ImVec2(pos.x - 1.0f, pos.y), outline, text);
    drawList->AddText(ImVec2(pos.x + 1.0f, pos.y), outline, text);
    drawList->AddText(ImVec2(pos.x, pos.y - 1.0f), outline, text);
    drawList->AddText(ImVec2(pos.x, pos.y + 1.0f), outline, text);
    drawList->AddText(pos, fill, text);
}

double computeNiceStep(double targetPixelSpacing, double zoom) {
    double rawStep = targetPixelSpacing / std::max(zoom, 1e-9);
    double exponent = std::floor(std::log10(rawStep));
    double base = std::pow(10.0, exponent);
    double norm = rawStep / base;
    double factor = 1.0;
    if (norm < 1.5) factor = 1.0;
    else if (norm < 3.5) factor = 2.0;
    else if (norm < 7.5) factor = 5.0;
    else factor = 10.0;
    return factor * base;
}

std::string formatTickValue(double val, double step, bool imaginary) {
    int decimals = 0;
    if (step < 1.0) {
        decimals = std::clamp(static_cast<int>(std::ceil(-std::log10(step) - 1e-9)), 0, 6);
    }
    if (std::abs(val) < step * 1e-6) {
        val = 0.0;
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), imaginary ? "%.*fi" : "%.*f", decimals, val);
    return std::string(buf);
}

// 在右侧画布区域内绘制自适应刻度网格与复平面坐标轴
void renderCoordinateAxes() {
    if (g_app.canvasWidth <= 4.0f || g_app.canvasHeight <= 4.0f) {
        return;
    }

    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    ImVec2 cMin(g_app.canvasX, g_app.canvasY);
    ImVec2 cMax(g_app.canvasX + g_app.canvasWidth, g_app.canvasY + g_app.canvasHeight);

    bg->PushClipRect(cMin, cMax, true);

    float axisX = g_app.canvasX + g_app.canvasWidth * 0.5f - static_cast<float>(g_app.centerX * g_app.zoom);
    float axisY = g_app.canvasY + g_app.canvasHeight * 0.5f + static_cast<float>(g_app.centerY * g_app.zoom);

    double minRe = g_app.centerX - (g_app.canvasWidth * 0.5) / g_app.zoom;
    double maxRe = g_app.centerX + (g_app.canvasWidth * 0.5) / g_app.zoom;
    double minIm = g_app.centerY - (g_app.canvasHeight * 0.5) / g_app.zoom;
    double maxIm = g_app.centerY + (g_app.canvasHeight * 0.5) / g_app.zoom;

    float scale = g_app.uiScale;
    double step = computeNiceStep(105.0 * scale, g_app.zoom);
    float tickWidth = std::max(ImGui::CalcTextSize(formatTickValue(minRe, step, false).c_str()).x,
                               ImGui::CalcTextSize(formatTickValue(maxRe, step, false).c_str()).x);
    if (step * g_app.zoom < tickWidth + 10.0f * scale) {
        step = computeNiceStep(2.0 * (tickWidth + 10.0f * scale), g_app.zoom);
    }

    double startRe = std::floor(minRe / step) * step;
    for (double r = startRe; r <= maxRe + step * 0.5; r += step) {
        float sx = g_app.canvasX + g_app.canvasWidth * 0.5f + static_cast<float>((r - g_app.centerX) * g_app.zoom);
        if (sx < cMin.x || sx > cMax.x) {
            continue;
        }
        bg->AddLine(ImVec2(sx, cMin.y), ImVec2(sx, cMax.y), IM_COL32(71, 85, 105, 45), 1.0f);
        if (std::abs(r) > step * 1e-4) {
            std::string label = formatTickValue(r, step, false);
            if (sx + 4.0f * scale + ImGui::CalcTextSize(label.c_str()).x > cMax.x) continue;
            float sy = std::clamp(axisY + 6.0f * scale, cMin.y + 4.0f * scale, cMax.y - 24.0f * scale);
            addOutlinedText(bg, ImVec2(sx + 4.0f * scale, sy), label.c_str());
        }
    }

    double startIm = std::floor(minIm / step) * step;
    for (double im = startIm; im <= maxIm + step * 0.5; im += step) {
        float sy = g_app.canvasY + g_app.canvasHeight * 0.5f - static_cast<float>((im - g_app.centerY) * g_app.zoom);
        if (sy < cMin.y || sy > cMax.y) {
            continue;
        }
        bg->AddLine(ImVec2(cMin.x, sy), ImVec2(cMax.x, sy), IM_COL32(71, 85, 105, 45), 1.0f);
        if (std::abs(im) > step * 1e-4) {
            std::string label = formatTickValue(im, step, true);
            ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            if (sy - textSize.y * 0.5f < cMin.y || sy + textSize.y * 0.5f > cMax.y) continue;
            float sx = std::clamp(axisX + 6.0f * scale, cMin.x + 4.0f * scale, cMax.x - textSize.x - 6.0f * scale);
            addOutlinedText(bg, ImVec2(sx, sy - textSize.y * 0.5f), label.c_str());
        }
    }

    if (axisY >= cMin.y && axisY <= cMax.y) {
        bg->AddLine(ImVec2(cMin.x, axisY), ImVec2(cMax.x, axisY), IM_COL32(100, 116, 139, 180), 2.0f);
    }
    if (axisX >= cMin.x && axisX <= cMax.x) {
        bg->AddLine(ImVec2(axisX, cMin.y), ImVec2(axisX, cMax.y), IM_COL32(100, 116, 139, 180), 2.0f);
    }
    if (axisX >= cMin.x + 18.0f * scale && axisX <= cMax.x - 6.0f * scale &&
        axisY >= cMin.y + 4.0f * scale && axisY <= cMax.y - 24.0f * scale) {
        addOutlinedText(bg, ImVec2(axisX - 16.0f * scale, axisY + 6.0f * scale), "0");
    }

    bg->PopClipRect();
    bg->AddRect(cMin, cMax, IM_COL32(148, 163, 184, 255), 0.0f, 0, 2.0f);
}

void drawQuadrantTable(ImDrawList* drawList, const ImVec2& startPos, float width) {
    float cellW = width * 0.5f;
    float cellH = 34.0f * g_app.uiScale;

    drawList->AddRectFilled(startPos, ImVec2(startPos.x + cellW, startPos.y + cellH), IM_COL32(0, 0, 120, 255), 4.0f, ImDrawFlags_RoundCornersTopLeft);
    drawList->AddRectFilled(ImVec2(startPos.x + cellW, startPos.y), ImVec2(startPos.x + width, startPos.y + cellH), IM_COL32(0, 0, 0, 255), 4.0f, ImDrawFlags_RoundCornersTopRight);
    drawList->AddRectFilled(ImVec2(startPos.x, startPos.y + cellH), ImVec2(startPos.x + cellW, startPos.y + cellH * 2.0f), IM_COL32(0, 0, 200, 255), 4.0f, ImDrawFlags_RoundCornersBottomLeft);
    drawList->AddRectFilled(ImVec2(startPos.x + cellW, startPos.y + cellH), ImVec2(startPos.x + width, startPos.y + cellH * 2.0f), IM_COL32(0, 0, 255, 255), 4.0f, ImDrawFlags_RoundCornersBottomRight);

    drawList->AddLine(ImVec2(startPos.x + cellW, startPos.y), ImVec2(startPos.x + cellW, startPos.y + cellH * 2.0f), IM_COL32(255, 255, 255, 70), 1.0f);
    drawList->AddLine(ImVec2(startPos.x, startPos.y + cellH), ImVec2(startPos.x + width, startPos.y + cellH), IM_COL32(255, 255, 255, 70), 1.0f);

    const char* labels[4] = { "Re<0, Im>0", "Re>0, Im>0", "Re<0, Im<0", "Re>0, Im<0" };
    ImVec2 centers[4] = {
        ImVec2(startPos.x + cellW * 0.5f, startPos.y + cellH * 0.5f),
        ImVec2(startPos.x + cellW * 1.5f, startPos.y + cellH * 0.5f),
        ImVec2(startPos.x + cellW * 0.5f, startPos.y + cellH * 1.5f),
        ImVec2(startPos.x + cellW * 1.5f, startPos.y + cellH * 1.5f)
    };
    for (int i = 0; i < 4; ++i) {
        ImVec2 ts = ImGui::CalcTextSize(labels[i]);
        drawList->AddText(ImVec2(centers[i].x - ts.x * 0.5f, centers[i].y - ts.y * 0.5f), IM_COL32(255, 255, 255, 245), labels[i]);
    }
    ImGui::Dummy(ImVec2(width, cellH * 2.0f + 4.0f));
}

std::string formatProbeNumber(double v) {
    char buf[48];
    double av = std::abs(v);
    if (av == 0.0) {
        return "0.0000";
    }
    if (av >= 1e6 || av < 1e-4) {
        std::snprintf(buf, sizeof(buf), "%.4e", v);
        return std::string(buf);
    }
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    return std::string(buf);
}

void drawProbeValue(const char* label, std::complex<double> value, const ImVec4& color) {
    ImGui::TextUnformatted(label);
    float valueX = ImGui::GetStyle().WindowPadding.x + ImGui::CalcTextSize("f(z) =").x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(valueX);
    if (!std::isfinite(value.real()) || !std::isfinite(value.imag())) {
        ImGui::TextColored(color, "%s", getStrings(g_app.lang).undefinedValue);
        return;
    }
    double re = value.real() == 0.0 ? 0.0 : value.real();
    double im = value.imag() == 0.0 ? 0.0 : value.imag();
    double r = std::hypot(re, im);
    double angle = std::atan2(im, re) / kPi;
    if (std::abs(angle) < 0.00005) {
        angle = 0.0;
    }

    std::string algStr = formatProbeNumber(re) + (im < 0.0 ? " - " : " + ") + formatProbeNumber(std::abs(im)) + "i";
    std::string polStr;
    if (r == 0.0) {
        polStr = "0.0000";
    }
    else {
        char angBuf[32];
        std::snprintf(angBuf, sizeof(angBuf), "%.4f", angle);
        polStr = formatProbeNumber(r) + (g_app.hasUnicodeFont ? " ∠ " : " /_ ") + angBuf + (g_app.hasUnicodeFont ? "π" : " pi");
    }

    const std::string* lines[2] = { &algStr, &polStr };
    for (int line = 0; line < 2; ++line) {
        if (line == 1) ImGui::SetCursorPosX(valueX);
        ImGui::TextColored(color, "%s", lines[line]->c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%.17g %c %.17gi\nr = %.17g", re, im < 0.0 ? '-' : '+', std::abs(im), r);
        }
    }
}

void openExternalUrl(const wchar_t* url) {
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
#else
    (void)url;
#endif
}

bool drawLinkText(const char* label, const ImVec4& color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    bool hovered = ImGui::IsItemHovered();
    if (hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImVec2 rMin = ImGui::GetItemRectMin();
        ImVec2 rMax = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(rMin.x, rMax.y), ImVec2(rMax.x, rMax.y), ImGui::ColorConvertFloat4ToU32(color), 1.0f);
    }
    return ImGui::IsItemClicked(ImGuiMouseButton_Left);
}

// 渲染双语“关于本软件”和纯英文“开源许可证”模态弹窗
void renderAboutAndLicensesModals() {
    const UiStrings& s = getStrings(g_app.lang);
    const float scale = g_app.uiScale;
    const ImVec4 accent(67.0f / 255.0f, 56.0f / 255.0f, 202.0f / 255.0f, 1.0f);

    if (g_app.requestOpenAbout) {
        if (!ImGui::IsPopupOpen(s.aboutDialogTitle)) {
            ImGui::OpenPopup(s.aboutDialogTitle);
        }
        g_app.requestOpenAbout = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(436.0f * scale, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * scale, 18.0f * scale));
    bool aboutOpen = true;
    if (ImGui::BeginPopupModal(s.aboutDialogTitle, &aboutOpen, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::SetWindowFontScale(1.22f);
        ImGui::TextUnformatted(s.appName);
        ImGui::SetWindowFontScale(1.0f);

        std::string verText = std::string("v") + kAppVersion;
        ImVec2 verSize = ImGui::CalcTextSize(verText.c_str());
        float padX = 8.0f * scale;
        float padY = 2.5f * scale;
        ImGui::SameLine(0.0f, 10.0f * scale);
        ImVec2 pillPos = ImGui::GetCursorScreenPos();
        pillPos.y += 1.0f * scale;
        ImVec2 pillMax(pillPos.x + verSize.x + padX * 2.0f, pillPos.y + verSize.y + padY * 2.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(pillPos, pillMax, IM_COL32(238, 242, 255, 255), 5.0f * scale);
        dl->AddRect(pillPos, pillMax, IM_COL32(199, 210, 254, 255), 5.0f * scale, 0, 1.0f);
        dl->AddText(ImVec2(pillPos.x + padX, pillPos.y + padY), ImGui::ColorConvertFloat4ToU32(accent), verText.c_str());
        ImGui::Dummy(ImVec2(verSize.x + padX * 2.0f, verSize.y + padY * 2.0f));

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(71.0f / 255.0f, 85.0f / 255.0f, 105.0f / 255.0f, 1.0f));
        ImGui::TextWrapped("%s", s.appSummary);
        ImGui::PopStyleColor();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::BeginTable("##AboutInfoTable", 2, ImGuiTableFlags_None)) {
            float labelColW = std::max({
                ImGui::CalcTextSize(s.aboutDownloads).x,
                ImGui::CalcTextSize(s.aboutWebTools).x,
                ImGui::CalcTextSize(s.aboutContact).x
            }) + 16.0f * scale;
            ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, labelColW);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", s.aboutDownloads);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (drawLinkText(g_app.hasUnicodeFont ? "apps.tttlab.com ↗" : "apps.tttlab.com", accent)) {
                openExternalUrl(L"https://apps.tttlab.com");
            }

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", s.aboutWebTools);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (drawLinkText(g_app.hasUnicodeFont ? "www.tttlab.com ↗" : "www.tttlab.com", accent)) {
                openExternalUrl(L"https://www.tttlab.com");
            }

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", s.aboutContact);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("contact@tttlab.com");
            bool isCopied = glfwGetTime() < g_app.copyFeedbackUntil;
            const char* copyLabel = isCopied ? s.copiedButton : s.copyButton;
            float copyBtnW = std::max(ImGui::CalcTextSize(s.copyButton).x, ImGui::CalcTextSize(s.copiedButton).x) + ImGui::GetStyle().FramePadding.x * 2.0f + 4.0f * scale;
            ImGui::SameLine();
            float copyShift = ImGui::GetContentRegionAvail().x - copyBtnW;
            if (copyShift > 0.0f) {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + copyShift);
            }
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(248.0f / 255.0f, 250.0f / 255.0f, 252.0f / 255.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(241.0f / 255.0f, 245.0f / 255.0f, 249.0f / 255.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(226.0f / 255.0f, 232.0f / 255.0f, 240.0f / 255.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, isCopied ? accent : ImVec4(51.0f / 255.0f, 65.0f / 255.0f, 85.0f / 255.0f, 1.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            if (ImGui::Button((std::string(copyLabel) + "###CopyEmailBtn").c_str(), ImVec2(copyBtnW, 0.0f))) {
                ImGui::SetClipboardText("contact@tttlab.com");
                g_app.copyFeedbackUntil = glfwGetTime() + 1.5;
                g_app.pendingFrames = 2;
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(4);

            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", g_app.hasUnicodeFont ? "© 2026 TTT Lab" : "(c) 2026 TTT Lab");
        float licBtnW = ImGui::CalcTextSize(s.licensesButton).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SameLine();
        float licShift = ImGui::GetContentRegionAvail().x - licBtnW;
        if (licShift > 0.0f) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + licShift);
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(241.0f / 255.0f, 245.0f / 255.0f, 249.0f / 255.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(226.0f / 255.0f, 232.0f / 255.0f, 240.0f / 255.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(71.0f / 255.0f, 85.0f / 255.0f, 105.0f / 255.0f, 1.0f));
        if (ImGui::Button((std::string(s.licensesButton) + "###OpenLicensesBtn").c_str(), ImVec2(licBtnW, 0.0f))) {
            g_app.requestOpenLicenses = true;
        }
        ImGui::PopStyleColor(4);

        if (g_app.requestOpenLicenses) {
            if (!ImGui::IsPopupOpen(s.licensesDialogTitle)) {
                ImGui::OpenPopup(s.licensesDialogTitle);
            }
            g_app.requestOpenLicenses = false;
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(580.0f * scale, 440.0f * scale), ImGuiCond_Appearing);
        bool licensesOpen = true;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 12.0f * scale));
        if (ImGui::BeginPopupModal(s.licensesDialogTitle, &licensesOpen, ImGuiWindowFlags_NoSavedSettings)) {
            static std::string licensesBuf = kThirdPartyLicensesText;
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::InputTextMultiline("##LicensesReadOnly",
                licensesBuf.data(),
                licensesBuf.size() + 1,
                ImVec2(-1.0f, -1.0f),
                ImGuiInputTextFlags_ReadOnly);
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();

        if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsPopupOpen(s.licensesDialogTitle)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// 渲染左侧全部控制面板与缓存图例
void renderSidebar(GLFWwindow* window, float winHeight, const std::vector<std::string>& presets) {
    const UiStrings& s = getStrings(g_app.lang);
    const float scale = g_app.uiScale;
    const float margin = std::round(6.0f * scale);
    ImGui::SetNextWindowPos(ImVec2(margin, margin), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(g_app.sidebarWidth, winHeight - 2 * margin), ImGuiCond_Always);
    ImGui::Begin("##Sidebar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove);

    const char* langLabel = g_app.hasUnicodeFont ? s.langButton : "EN";
    float langBtnW = ImGui::CalcTextSize(langLabel).x + ImGui::GetStyle().FramePadding.x * 2.0f + 6.0f * scale;
    float aboutBtnW = ImGui::CalcTextSize(s.aboutButton).x + ImGui::GetStyle().FramePadding.x * 2.0f + 6.0f * scale;

    ImGui::BeginDisabled(!g_app.hasUnicodeFont);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(248.0f / 255.0f, 250.0f / 255.0f, 252.0f / 255.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(241.0f / 255.0f, 245.0f / 255.0f, 249.0f / 255.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(226.0f / 255.0f, 232.0f / 255.0f, 240.0f / 255.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(30.0f / 255.0f, 41.0f / 255.0f, 59.0f / 255.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    if (ImGui::Button((std::string(langLabel) + "###LangToggle").c_str(), ImVec2(langBtnW, 0.0f))) {
        g_app.lang = (g_app.lang == Language::ZH) ? Language::EN : Language::ZH;
        glfwSetWindowTitle(window, getWindowTitle(g_app.lang).c_str());
    }
    ImGui::EndDisabled();

    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - aboutBtnW);
    if (ImGui::Button((std::string(s.aboutButton) + "###AboutBtn").c_str(), ImVec2(aboutBtnW, 0.0f))) {
        g_app.requestOpenAbout = true;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);

    ImGui::SeparatorText(s.formulaPanelTitle);
    ImGui::TextUnformatted(s.formulaPrompt);

    ImGui::SetNextItemWidth(-1.0f);
    ImVec4 inputBg = g_app.isValidFormula
        ? ImVec4(241.0f / 255.0f, 245.0f / 255.0f, 249.0f / 255.0f, 1.0f)
        : ImVec4(254.0f / 255.0f, 226.0f / 255.0f, 226.0f / 255.0f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, inputBg);
    if (ImGui::InputText("##FormulaInput", &g_app.formulaInput)) {
        applyFormulaExpression(g_app.formulaInput);
    }
    ImGui::PopStyleColor();

    if (!g_app.isValidFormula) {
        std::string errMsg;
        if (g_app.shaderMissing) {
            errMsg = s.shaderLoadError;
        }
        else if (g_app.shaderError) {
            errMsg = formatShaderCompileError(g_app.lang, g_app.shaderErrorLog);
        }
        else {
            errMsg = formatParseError(g_app.lang, g_app.lastParseResult);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(185.0f / 255.0f, 28.0f / 255.0f, 28.0f / 255.0f, 1.0f));
        ImGui::TextWrapped("%s", errMsg.c_str());
        if (g_app.parser.hasValidExpression()) ImGui::TextDisabled("%s", s.previousFormula);
        ImGui::PopStyleColor();
    }
    else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(100.0f / 255.0f, 116.0f / 255.0f, 139.0f / 255.0f, 1.0f));
        ImGui::TextWrapped("%s", s.syntaxHint);
        ImGui::PopStyleColor();
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    float availW = ImGui::GetContentRegionAvail().x;
    float btnSpacing = ImGui::GetStyle().ItemSpacing.x;
    float btnW = (availW - btnSpacing * 2.0f) / 3.0f;
    for (size_t i = 0; i < presets.size(); ++i) {
        if (ImGui::Button(presets[i].c_str(), ImVec2(btnW, 0.0f))) {
            g_app.formulaInput = presets[i];
            applyFormulaExpression(g_app.formulaInput);
        }
        if ((i + 1) % 3 != 0 && i + 1 < presets.size()) {
            ImGui::SameLine();
        }
    }
    ImGui::PopStyleColor();

    ImGui::SeparatorText(s.detectorPanelTitle);
    if (g_app.hasProbe && g_app.parser.hasValidExpression()) {
        std::complex<double> z(g_app.cachedZRe, g_app.cachedZIm);
        drawProbeValue("z =", z, ImVec4(0.11f, 0.31f, 0.85f, 1.0f));
        drawProbeValue("f(z) =", g_app.parser.evaluate(z), ImVec4(0.02f, 0.47f, 0.34f, 1.0f));
    }
    else {
        ImGui::TextDisabled("%s", s.probeHint);
        ImGui::Dummy(ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 3 - ImGui::GetStyle().ItemSpacing.y));
    }

    ImGui::SeparatorText(s.renderModePanelTitle);
    ImGui::RadioButton(s.modePolar, &g_app.colorMode, 0);
    ImGui::SameLine(0.0f, 24.0f * scale);
    ImGui::RadioButton(s.modeCartesian, &g_app.colorMode, 1);

    ImGui::Separator();
    if (g_app.colorMode == 0) {
        ImGui::TextUnformatted(s.polarParams);
        bool contours = (g_app.showContours == 1);
        if (ImGui::Checkbox(s.showContours, &contours)) {
            g_app.showContours = contours ? 1 : 0;
        }
    }
    else {
        ImGui::TextUnformatted(s.cartesianParams);
        ImGui::RadioButton(s.styleSine, &g_app.cartesianStyle, 0);
        ImGui::SameLine(0.0f, 20.0f * scale);
        ImGui::RadioButton(s.styleLinear, &g_app.cartesianStyle, 1);
        bool blueSign = (g_app.useBlueSign == 1);
        if (ImGui::Checkbox(s.enableBlueSign, &blueSign)) {
            g_app.useBlueSign = blueSign ? 1 : 0;
        }
    }
    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    if (ImGui::Button(s.resetView, ImVec2(-1.0f, 30.0f * scale))) {
        g_app.centerX = 0.0;
        g_app.centerY = 0.0;
        g_app.zoom = 150.0;
    }
    ImGui::PopStyleColor();

    if (g_app.precisionLimited) ImGui::TextWrapped("%s", s.precisionLimit);
    ImGui::SeparatorText(g_app.colorMode == 0 ? s.legendPolarTitle : s.legendCartesianTitle);
    ImGui::TextDisabled("%s", s.invalidColor);
    ensureLegendTextures();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    float legendAvailW = ImGui::GetContentRegionAvail().x;

    if (g_app.colorMode == 0) {
        ImGui::TextUnformatted(s.brightnessModulus);
        ImVec2 barPos = ImGui::GetCursorScreenPos();
        float barW = std::max(60.0f, legendAvailW);
        float barH = 22.0f * scale;
        ImGui::Image(toImTextureID(g_app.polarBarTex), ImVec2(barW, barH));
        for (int k = 0; k <= 5; ++k) {
            float kx = barPos.x + (static_cast<float>(k) / 5.0f) * barW;
            drawList->AddLine(ImVec2(kx, barPos.y), ImVec2(kx, barPos.y + barH), IM_COL32(180, 50, 50, 200), 1.5f);
            std::string tick = std::to_string(k);
            float tw = ImGui::CalcTextSize(tick.c_str()).x;
            float x = std::clamp(kx - tw * 0.5f, barPos.x, barPos.x + barW - tw);
            drawList->AddText(ImVec2(x, barPos.y + barH + 3.0f * scale), ImGui::GetColorU32(ImGuiCol_Text), tick.c_str());
        }
        ImGui::Dummy(ImVec2(0, ImGui::GetTextLineHeight()));
        if (ImGui::BeginTable("##HueLegendTable", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Wheel", ImGuiTableColumnFlags_WidthFixed, 150.0f * scale);
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(s.hueArgument);
            ImGui::Spacing();
            ImGui::TextUnformatted(s.hueRed);
            ImGui::TextUnformatted(g_app.hasUnicodeFont ? s.hueCyan : "Cyan: pi (-Re)");
            ImGui::TextUnformatted(g_app.hasUnicodeFont ? s.hueGreen : "Green: pi/2 (+Im)");
            ImGui::TextUnformatted(g_app.hasUnicodeFont ? s.huePurple : "Purple: -pi/2 (-Im)");

            ImGui::TableNextColumn();
            ImVec2 wheelOrigin = ImGui::GetCursorScreenPos();
            float wheelSize = 96.0f * scale;
            ImVec2 imgPos(wheelOrigin.x + 27.0f * scale, wheelOrigin.y + 18.0f * scale);
            ImGui::SetCursorScreenPos(imgPos);
            ImGui::Image(toImTextureID(g_app.hueWheelTex), ImVec2(wheelSize, wheelSize));

            ImVec2 wCenter(imgPos.x + wheelSize * 0.5f, imgPos.y + wheelSize * 0.5f);
            float wRadius = wheelSize * 0.5f;
            drawList->AddCircle(wCenter, wRadius - 1.0f, IM_COL32(148, 163, 184, 255), 0, 1.2f);
            drawList->AddText(ImVec2(wCenter.x + wRadius + 3.0f * scale, wCenter.y - 9.0f * scale), IM_COL32(15, 23, 42, 255), "0");
            drawList->AddText(ImVec2(wCenter.x - 14.0f * scale, wCenter.y - wRadius - 18.0f * scale), IM_COL32(15, 23, 42, 255), g_app.hasUnicodeFont ? "π/2" : "pi/2");
            const char* leftLabel = g_app.hasUnicodeFont ? "π" : "pi";
            float leftX = wCenter.x - wRadius - ImGui::CalcTextSize(leftLabel).x - 3.0f * scale;
            drawList->AddText(ImVec2(leftX, wCenter.y - 9.0f * scale), IM_COL32(15, 23, 42, 255), leftLabel);
            drawList->AddText(ImVec2(wCenter.x - 18.0f * scale, wCenter.y + wRadius + 2.0f * scale), IM_COL32(15, 23, 42, 255), g_app.hasUnicodeFont ? "-π/2" : "-pi/2");
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetTextLineHeight()));

            ImGui::EndTable();
        }
    }
    else {
        if (g_app.cartesianStyle == 0) {
            ImGui::BulletText("%s", g_app.hasUnicodeFont ? s.sineFormulaR : "R = 255 (1 - sin(|pi Re(f(z))|)) / 2");
            ImGui::BulletText("%s", g_app.hasUnicodeFont ? s.sineFormulaG : "G = 255 (1 - sin(|pi Im(f(z))|)) / 2");
        }
        else {
            ImGui::BulletText("%s", s.linearFormulaR);
            ImGui::BulletText("%s", s.linearFormulaG);
        }

        ImVec2 gridPos = ImGui::GetCursorScreenPos();
        float previewW = std::max(80.0f, legendAvailW);
        float previewH = 72.0f * scale;
        ImGui::Image(toImTextureID(g_app.cartesianGridTex), ImVec2(previewW, previewH));
        addOutlinedText(drawList, ImVec2(gridPos.x + 8.0f * scale, gridPos.y + 4.0f * scale), "Re -> Red");
        addOutlinedText(drawList, ImVec2(gridPos.x + 8.0f * scale, gridPos.y + previewH - 22.0f * scale), "Im -> Green");

        if (g_app.useBlueSign == 1) {
            ImGui::Spacing();
            ImGui::BulletText("%s", s.blueChannelLabel);
            ImVec2 tableStart = ImGui::GetCursorScreenPos();
            drawQuadrantTable(drawList, tableStart, previewW);
        }
    }
    ImGui::End();
}

void showStartupError(Language lang, const wchar_t* zhMsg, const wchar_t* enMsg) {
#ifdef _WIN32
    const wchar_t* title = (lang == Language::ZH) ? L"复变函数可视化计算器" : L"Complex Function Visualizer";
    MessageBoxW(nullptr, (lang == Language::ZH) ? zhMsg : enMsg, title, MB_OK | MB_ICONERROR);
#else
    (void)lang;
    (void)zhMsg;
    (void)enMsg;
#endif
}

}

int main(int argc, char** argv) {
    g_app.lang = detectSystemLanguage();
    fs::path exeDir = getExecutableDir(argc > 0 ? argv[0] : nullptr);

    if (!glfwInit()) {
        showStartupError(g_app.lang,
            L"无法初始化图形子系统 (GLFW)。",
            L"Failed to initialize graphics subsystem (GLFW).");
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    float initialScale = 1.0f;
    int workWidth = 1440, workHeight = 960;
    if (GLFWmonitor* monitor = glfwGetPrimaryMonitor()) {
        glfwGetMonitorContentScale(monitor, &initialScale, nullptr);
        glfwGetMonitorWorkarea(monitor, nullptr, nullptr, &workWidth, &workHeight);
    }
    int initialWidth = std::min(workWidth, static_cast<int>(1440 * initialScale));
    int initialHeight = std::min(workHeight - static_cast<int>(48 * initialScale), static_cast<int>(900 * initialScale));
    GLFWwindow* window = glfwCreateWindow(initialWidth, initialHeight, getWindowTitle(g_app.lang).c_str(), nullptr, nullptr);
    if (!window) {
        showStartupError(g_app.lang,
            L"无法创建 OpenGL 3.3 窗口，请检查显卡驱动是否支持 OpenGL 3.3 Core。",
            L"Failed to create an OpenGL 3.3 window. Please ensure your graphics driver supports OpenGL 3.3 Core.");
        glfwTerminate();
        return -1;
    }
#ifdef _WIN32
    if (HWND hwnd = glfwGetWin32Window(window)) {
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        HICON hIconBig = static_cast<HICON>(LoadImageW(
            hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
        HICON hIconSmall = static_cast<HICON>(LoadImageW(
            hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        if (hIconBig) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIconBig));
        }
        if (hIconSmall) {
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIconSmall));
        }
    }
#endif
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    glfwSetWindowRefreshCallback(window, [](GLFWwindow*) { g_app.pendingFrames = 2; });
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int, int) { g_app.pendingFrames = 3; });
    glfwSetWindowContentScaleCallback(window, [](GLFWwindow*, float, float) { g_app.pendingFrames = 3; });
    glfwSetWindowFocusCallback(window, [](GLFWwindow*, int) { g_app.pendingFrames = 3; });
    glfwSetCursorEnterCallback(window, [](GLFWwindow*, int) { g_app.pendingFrames = 3; });
    glfwSetCursorPosCallback(window, [](GLFWwindow*, double, double) { g_app.pendingFrames = 2; });
    glfwSetMouseButtonCallback(window, [](GLFWwindow*, int, int, int) { g_app.pendingFrames = 3; });
    glfwSetKeyCallback(window, [](GLFWwindow*, int, int, int, int) { g_app.pendingFrames = 3; });
    glfwSetCharCallback(window, [](GLFWwindow*, unsigned int) { g_app.pendingFrames = 3; });
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetWindowSizeLimits(window, 960, 680, GLFW_DONT_CARE, GLFW_DONT_CARE);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        showStartupError(g_app.lang,
            L"无法加载 OpenGL 函数入口 (GLAD)。",
            L"Failed to load OpenGL entry points (GLAD).");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui::GetPlatformIO().Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
        const char* text = glfwGetClipboardString(nullptr);
        if (!text || !std::strchr(text, '\t')) return text;
        static std::string spaced;
        spaced = text;
        std::replace(spaced.begin(), spaced.end(), '\t', ' ');
        return spaced.c_str();
    };
    ImGui_ImplOpenGL3_Init("#version 330");
    setupStyle();
    g_app.hasUnicodeFont = loadAppFont(io);
    if (!g_app.hasUnicodeFont) {
        g_app.lang = Language::EN;
        glfwSetWindowTitle(window, getWindowTitle(g_app.lang).c_str());
    }
    g_app.useFp64 = glfwExtensionSupported("GL_ARB_gpu_shader_fp64") == GLFW_TRUE;

    fs::path vertPath = locateShaderFile(exeDir, "complex.vert");
    fs::path fragPath = locateShaderFile(exeDir, "complex.frag");
    std::string vertSource;
    bool externalLoaded = !vertPath.empty() && !fragPath.empty() &&
                          readTextFile(vertPath, vertSource) &&
                          readTextFile(fragPath, g_app.fragTemplate);
    if (!externalLoaded) {
        vertSource = kEmbeddedVertexShader;
        g_app.fragTemplate = kEmbeddedFragmentShader;
    }

    std::string vertErr;
    g_app.vertexShader = compileVertexShaderSource(vertSource, vertErr);
    if (g_app.vertexShader == 0) {
        g_app.shaderError = true;
        g_app.shaderErrorLog = vertErr;
        g_app.isValidFormula = false;
    }
    else {
        applyFormulaExpression(g_app.formulaInput);
    }

    const float vertices[] = {
        -1.0f,  1.0f,  -1.0f, -1.0f,   1.0f, -1.0f,
        -1.0f,  1.0f,   1.0f, -1.0f,   1.0f,  1.0f
    };
    GLuint vbo = 0;
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    const std::vector<std::string> presets = {
        "z",          "exp(1/z)",   "z^z",
        "sin(z)",     "atan(z)",    "exp(i*z)"
    };

    GLuint plotTexture = 0, plotFramebuffer = 0;
    glGenTextures(1, &plotTexture);
    glBindTexture(GL_TEXTURE_2D, plotTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &plotFramebuffer);
    int textureW = 0, textureH = 0;
    using PlotKey = std::tuple<std::uint64_t, double, double, double, float, float, int, int, int, int, int, int>;
    PlotKey previousPlot{};
    double nextBlink = 0.0;
    while (!glfwWindowShouldClose(window)) {
        if (g_app.pendingFrames > 0) {
            glfwPollEvents();
        }
        else if (glfwGetTime() < g_app.copyFeedbackUntil) {
            double remaining = g_app.copyFeedbackUntil - glfwGetTime();
            if (remaining > 0.0) glfwWaitEventsTimeout(remaining);
            if (glfwGetTime() >= g_app.copyFeedbackUntil) g_app.pendingFrames = std::max(g_app.pendingFrames, 1);
        }
        else if (io.WantTextInput || ImGui::IsAnyItemActive()) {
            double remaining = nextBlink - glfwGetTime();
            if (remaining > 0.0) glfwWaitEventsTimeout(remaining);
            if (glfwGetTime() >= nextBlink) g_app.pendingFrames = std::max(g_app.pendingFrames, 1);
        }
        else {
            glfwWaitEvents();
        }
        if (glfwWindowShouldClose(window)) break;
        if (g_app.pendingFrames == 0) continue;
        --g_app.pendingFrames;
        nextBlink = glfwGetTime() + 0.16;

        int winW = 1;
        int winH = 1;
        int fbW = 1;
        int fbH = 1;
        glfwGetWindowSize(window, &winW, &winH);
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (winW <= 0 || winH <= 0 || fbW <= 0 || fbH <= 0) {
            glfwWaitEvents();
            g_app.pendingFrames = 2;
            continue;
        }

        double mouseX = 0.0;
        double mouseY = 0.0;
        glfwGetCursorPos(window, &mouseX, &mouseY);

        float dpi = 1.0f;
        glfwGetWindowContentScale(window, &dpi, nullptr);
        float scale = std::clamp(dpi * winW / fbW, 1.0f, std::max(1.0f, std::min(winW / 960.0f, winH / 620.0f)));
        if (g_app.uiScale != scale) {
            g_app.uiScale = scale;
            setupStyle();
            g_app.pendingFrames = 2;
        }
        g_app.sidebarWidth = std::round(400.0f * scale);
        const float margin = std::round(6.0f * scale);
        g_app.canvasX = g_app.sidebarWidth + margin * 2.0f;
        g_app.canvasY = margin;
        g_app.canvasWidth = std::max(1.0f, static_cast<float>(winW) - g_app.canvasX - margin);
        g_app.canvasHeight = std::max(1.0f, static_cast<float>(winH) - g_app.canvasY - margin);

        bool isMouseInCanvas = (mouseX >= g_app.canvasX && mouseX <= g_app.canvasX + g_app.canvasWidth &&
                                mouseY >= g_app.canvasY && mouseY <= g_app.canvasY + g_app.canvasHeight);
        bool shouldUpdateDetector = isMouseInCanvas && (!io.WantCaptureMouse) && glfwGetWindowAttrib(window, GLFW_HOVERED);

        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
            if (!g_app.isDragging) {
                if (!io.WantCaptureMouse && isMouseInCanvas) {
                    g_app.isDragging = true;
                    g_app.lastMouseX = mouseX;
                    g_app.lastMouseY = mouseY;
                }
            }
            else {
                double dx = mouseX - g_app.lastMouseX;
                double dy = mouseY - g_app.lastMouseY;
                g_app.centerX -= dx / g_app.zoom;
                g_app.centerY += dy / g_app.zoom;
                g_app.lastMouseX = mouseX;
                g_app.lastMouseY = mouseY;
            }
        }
        else {
            g_app.isDragging = false;
        }

        double safeZoom = maxZoom(g_app.centerX, g_app.centerY);
        g_app.precisionLimited = safeZoom < 1e6 && g_app.zoom >= safeZoom * (1.0 - 1e-14);
        g_app.zoom = std::min(g_app.zoom, safeZoom);
        if (shouldUpdateDetector) {
            double canvasCenterX = g_app.canvasX + g_app.canvasWidth * 0.5;
            double canvasCenterY = g_app.canvasY + g_app.canvasHeight * 0.5;
            g_app.cachedZRe = (mouseX - canvasCenterX) / g_app.zoom + g_app.centerX;
            g_app.cachedZIm = -(mouseY - canvasCenterY) / g_app.zoom + g_app.centerY;
            g_app.hasProbe = true;
        }

        glViewport(0, 0, fbW, fbH);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        renderSidebar(window, static_cast<float>(winH), presets);
        renderAboutAndLicensesModals();

        if (g_app.shaderProgram != 0) {
            float scaleX = static_cast<float>(fbW) / static_cast<float>(winW);
            float scaleY = static_cast<float>(fbH) / static_cast<float>(winH);
            GLint glX = static_cast<GLint>(std::round(g_app.canvasX * scaleX));
            GLint glY = static_cast<GLint>(std::round((static_cast<float>(winH) - (g_app.canvasY + g_app.canvasHeight)) * scaleY));
            GLsizei glW = static_cast<GLsizei>(std::round(g_app.canvasWidth * scaleX));
            GLsizei glH = static_cast<GLsizei>(std::round(g_app.canvasHeight * scaleY));
            PlotKey key{g_app.shaderGeneration, g_app.centerX, g_app.centerY, g_app.zoom,
                        g_app.canvasWidth, g_app.canvasHeight, glW, glH, g_app.colorMode,
                        g_app.showContours, g_app.cartesianStyle, g_app.useBlueSign};
            if (key != previousPlot) {
                glBindFramebuffer(GL_FRAMEBUFFER, plotFramebuffer);
                if (textureW != glW || textureH != glH) {
                    glBindTexture(GL_TEXTURE_2D, plotTexture);
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, glW, glH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, plotTexture, 0);
                    textureW = glW;
                    textureH = glH;
                }
                bool cached = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
                if (!cached) glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(cached ? 0 : glX, cached ? 0 : glY, glW, glH);
                glUseProgram(g_app.shaderProgram);
                glUniform2f(glGetUniformLocation(g_app.shaderProgram, "u_center"), static_cast<float>(g_app.centerX), static_cast<float>(g_app.centerY));
                glUniform2f(glGetUniformLocation(g_app.shaderProgram, "u_centerLow"),
                            static_cast<float>(g_app.centerX - static_cast<float>(g_app.centerX)),
                            static_cast<float>(g_app.centerY - static_cast<float>(g_app.centerY)));
                glUniform1f(glGetUniformLocation(g_app.shaderProgram, "u_zoom"), static_cast<float>(g_app.zoom));
                glUniform2f(glGetUniformLocation(g_app.shaderProgram, "u_screenSize"), g_app.canvasWidth, g_app.canvasHeight);
                glUniform1i(glGetUniformLocation(g_app.shaderProgram, "u_colorMode"), g_app.colorMode);
                glUniform1i(glGetUniformLocation(g_app.shaderProgram, "u_showContours"), g_app.showContours);
                glUniform1i(glGetUniformLocation(g_app.shaderProgram, "u_cartesianStyle"), g_app.cartesianStyle);
                glUniform1i(glGetUniformLocation(g_app.shaderProgram, "u_useBlueSign"), g_app.useBlueSign);

                glBindVertexArray(vao);
                glDrawArrays(GL_TRIANGLES, 0, 6);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                if (cached) previousPlot = key;
            }
            if (previousPlot == key) {
                ImGui::GetBackgroundDrawList()->AddImage(toImTextureID(plotTexture),
                    ImVec2(g_app.canvasX, g_app.canvasY),
                    ImVec2(g_app.canvasX + g_app.canvasWidth, g_app.canvasY + g_app.canvasHeight),
                    ImVec2(0, 1), ImVec2(1, 0));
            }
        }

        renderCoordinateAxes();
        glViewport(0, 0, fbW, fbH);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    glDeleteFramebuffers(1, &plotFramebuffer);
    glDeleteTextures(1, &plotTexture);
    if (g_app.polarBarTex != 0) glDeleteTextures(1, &g_app.polarBarTex);
    if (g_app.hueWheelTex != 0) glDeleteTextures(1, &g_app.hueWheelTex);
    if (g_app.cartesianGridTex != 0) glDeleteTextures(1, &g_app.cartesianGridTex);
    if (g_app.shaderProgram != 0) glDeleteProgram(g_app.shaderProgram);
    if (g_app.vertexShader != 0) glDeleteShader(g_app.vertexShader);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
