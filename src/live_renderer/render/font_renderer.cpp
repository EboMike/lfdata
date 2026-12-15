/**
 * @file font_renderer.cpp
 * @brief FontRenderer implementation with TrueType font baking and rendering.
 */

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#include "live_renderer/render/font_renderer.hpp"

#include <SDL.h>
#include <SDL_opengl.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace live_renderer {

namespace {

constexpr int kGlyphAtlasPadding = 4;
constexpr float kInvSqrt2 = 0.70710678f;

using GlGenerateMipmapFn = void (APIENTRY*)(GLenum target);

GlGenerateMipmapFn ResolveGlGenerateMipmap() {
    static GlGenerateMipmapFn fn = nullptr;
    static bool resolved = false;
    if (!resolved) {
        resolved = true;
        if (SDL_GL_GetCurrentContext() != nullptr) {
            fn = reinterpret_cast<GlGenerateMipmapFn>(
                SDL_GL_GetProcAddress("glGenerateMipmap"));
        }
    }
    return fn;
}

// Standard 8x8 monochrome bitmap font glyphs for ASCII 32 (' ') to 126 ('~')
const uint8_t kFont8x8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 32 ' '
    {0x18,0x3c,0x3c,0x18,0x18,0x00,0x18,0x00}, // 33 '!'
    {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, // 34 '"'
    {0x6c,0x6c,0xfe,0x6c,0xfe,0x6c,0x6c,0x00}, // 35 '#'
    {0x18,0x3e,0x60,0x3c,0x06,0x7c,0x18,0x00}, // 36 '$'
    {0x00,0x63,0x66,0x0c,0x18,0x33,0x63,0x00}, // 37 '%'
    {0x38,0x6c,0x38,0x76,0xdc,0xcc,0x76,0x00}, // 38 '&'
    {0x30,0x30,0x10,0x20,0x00,0x00,0x00,0x00}, // 39 '\''
    {0x0c,0x18,0x30,0x30,0x30,0x18,0x0c,0x00}, // 40 '('
    {0x30,0x18,0x0c,0x0c,0x0c,0x18,0x30,0x00}, // 41 ')'
    {0x00,0x66,0x3c,0xff,0x3c,0x66,0x00,0x00}, // 42 '*'
    {0x00,0x18,0x18,0x7e,0x18,0x18,0x00,0x00}, // 43 '+'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, // 44 ','
    {0x00,0x00,0x00,0x7e,0x00,0x00,0x00,0x00}, // 45 '-'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, // 46 '.'
    {0x03,0x06,0x0c,0x18,0x30,0x60,0x40,0x00}, // 47 '/'
    {0x3c,0x66,0x6e,0x76,0x66,0x66,0x3c,0x00}, // 48 '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7e,0x00}, // 49 '1'
    {0x3c,0x66,0x06,0x0c,0x18,0x30,0x7e,0x00}, // 50 '2'
    {0x3c,0x66,0x06,0x1c,0x06,0x66,0x3c,0x00}, // 51 '3'
    {0x0c,0x1c,0x34,0x64,0x7e,0x04,0x0c,0x00}, // 52 '4'
    {0x7e,0x60,0x7c,0x06,0x06,0x66,0x3c,0x00}, // 53 '5'
    {0x1c,0x30,0x60,0x7c,0x66,0x66,0x3c,0x00}, // 54 '6'
    {0x7e,0x06,0x0c,0x18,0x30,0x30,0x30,0x00}, // 55 '7'
    {0x3c,0x66,0x66,0x3c,0x66,0x66,0x3c,0x00}, // 56 '8'
    {0x3c,0x66,0x66,0x3e,0x06,0x0c,0x38,0x00}, // 57 '9'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}, // 58 ':'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}, // 59 ';'
    {0x06,0x0c,0x18,0x30,0x18,0x0c,0x06,0x00}, // 60 '<'
    {0x00,0x00,0x7e,0x00,0x7e,0x00,0x00,0x00}, // 61 '='
    {0x30,0x18,0x0c,0x06,0x0c,0x18,0x30,0x00}, // 62 '>'
    {0x3c,0x66,0x06,0x0c,0x18,0x00,0x18,0x00}, // 63 '?'
    {0x3c,0x66,0x6e,0x6a,0x6e,0x60,0x3c,0x00}, // 64 '@'
    {0x18,0x3c,0x66,0x66,0x7e,0x66,0x66,0x00}, // 65 'A'
    {0x7c,0x66,0x66,0x7c,0x66,0x66,0x7c,0x00}, // 66 'B'
    {0x3c,0x66,0x60,0x60,0x60,0x66,0x3c,0x00}, // 67 'C'
    {0x78,0x6c,0x66,0x66,0x66,0x6c,0x78,0x00}, // 68 'D'
    {0x7e,0x60,0x60,0x7c,0x60,0x60,0x7e,0x00}, // 69 'E'
    {0x7e,0x60,0x60,0x7c,0x60,0x60,0x60,0x00}, // 70 'F'
    {0x3c,0x66,0x60,0x6e,0x66,0x66,0x3e,0x00}, // 71 'G'
    {0x66,0x66,0x66,0x7e,0x66,0x66,0x66,0x00}, // 72 'H'
    {0x3c,0x18,0x18,0x18,0x18,0x18,0x3c,0x00}, // 73 'I'
    {0x0e,0x06,0x06,0x06,0x06,0x66,0x3c,0x00}, // 74 'J'
    {0x66,0x6c,0x78,0x70,0x78,0x6c,0x66,0x00}, // 75 'K'
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7e,0x00}, // 76 'L'
    {0x63,0x77,0x7f,0x6b,0x63,0x63,0x63,0x00}, // 77 'M'
    {0x66,0x76,0x7e,0x7e,0x6e,0x66,0x66,0x00}, // 78 'N'
    {0x3c,0x66,0x66,0x66,0x66,0x66,0x3c,0x00}, // 79 'O'
    {0x7c,0x66,0x66,0x7c,0x60,0x60,0x60,0x00}, // 80 'P'
    {0x3c,0x66,0x66,0x66,0x6a,0x6c,0x36,0x00}, // 81 'Q'
    {0x7c,0x66,0x66,0x7c,0x6c,0x66,0x66,0x00}, // 82 'R'
    {0x3c,0x66,0x60,0x3c,0x06,0x66,0x3c,0x00}, // 83 'S'
    {0x7e,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // 84 'T'
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3c,0x00}, // 85 'U'
    {0x66,0x66,0x66,0x66,0x66,0x3c,0x18,0x00}, // 86 'V'
    {0x63,0x63,0x63,0x6b,0x7f,0x77,0x63,0x00}, // 87 'W'
    {0x66,0x66,0x3c,0x18,0x3c,0x66,0x66,0x00}, // 88 'X'
    {0x66,0x66,0x66,0x3c,0x18,0x18,0x18,0x00}, // 89 'Y'
    {0x7e,0x06,0x0c,0x18,0x30,0x60,0x7e,0x00}, // 90 'Z'
    {0x3c,0x30,0x30,0x30,0x30,0x30,0x3c,0x00}, // 91 '['
    {0x60,0x30,0x18,0x0c,0x06,0x03,0x01,0x00}, // 92 '\\'
    {0x3c,0x0c,0x0c,0x0c,0x0c,0x0c,0x3c,0x00}, // 93 ']'
    {0x08,0x1c,0x36,0x63,0x00,0x00,0x00,0x00}, // 94 '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff}, // 95 '_'
    {0x18,0x18,0x0c,0x00,0x00,0x00,0x00,0x00}, // 96 '`'
    {0x00,0x00,0x3c,0x06,0x3e,0x66,0x3e,0x00}, // 97 'a'
    {0x60,0x60,0x7c,0x66,0x66,0x66,0x7c,0x00}, // 98 'b'
    {0x00,0x00,0x3c,0x66,0x60,0x66,0x3c,0x00}, // 99 'c'
    {0x06,0x06,0x3e,0x66,0x66,0x66,0x3e,0x00}, // 100 'd'
    {0x00,0x00,0x3c,0x66,0x7e,0x60,0x3c,0x00}, // 101 'e'
    {0x1c,0x30,0x78,0x30,0x30,0x30,0x30,0x00}, // 102 'f'
    {0x00,0x00,0x3e,0x66,0x66,0x3e,0x06,0x3c}, // 103 'g'
    {0x60,0x60,0x7c,0x66,0x66,0x66,0x66,0x00}, // 104 'h'
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3c,0x00}, // 105 'i'
    {0x06,0x00,0x0e,0x06,0x06,0x66,0x3c,0x00}, // 106 'j'
    {0x60,0x60,0x66,0x6c,0x78,0x6c,0x66,0x00}, // 107 'k'
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3c,0x00}, // 108 'l'
    {0x00,0x00,0x66,0x7f,0x7f,0x6b,0x63,0x00}, // 109 'm'
    {0x00,0x00,0x7c,0x66,0x66,0x66,0x66,0x00}, // 110 'n'
    {0x00,0x00,0x3c,0x66,0x66,0x66,0x3c,0x00}, // 111 'o'
    {0x00,0x00,0x7c,0x66,0x66,0x7c,0x60,0x60}, // 112 'p'
    {0x00,0x00,0x3e,0x66,0x66,0x3e,0x06,0x06}, // 113 'q'
    {0x00,0x00,0x7c,0x66,0x60,0x60,0x60,0x00}, // 114 'r'
    {0x00,0x00,0x3e,0x60,0x3c,0x06,0x7c,0x00}, // 115 's'
    {0x18,0x18,0x7e,0x18,0x18,0x18,0x0e,0x00}, // 116 't'
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3e,0x00}, // 117 'u'
    {0x00,0x00,0x66,0x66,0x66,0x3c,0x18,0x00}, // 118 'v'
    {0x00,0x00,0x63,0x6b,0x7f,0x77,0x36,0x00}, // 119 'w'
    {0x00,0x00,0x66,0x3c,0x18,0x3c,0x66,0x00}, // 120 'x'
    {0x00,0x00,0x66,0x66,0x66,0x3e,0x06,0x3c}, // 121 'y'
    {0x00,0x00,0x7e,0x0c,0x18,0x30,0x7e,0x00}, // 122 'z'
    {0x0e,0x18,0x18,0x70,0x18,0x18,0x0e,0x00}, // 123 '{'
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, // 124 '|'
    {0x70,0x18,0x18,0x0e,0x18,0x18,0x70,0x00}, // 125 '}'
    {0x36,0x5c,0x00,0x00,0x00,0x00,0x00,0x00}  // 126 '~'
};

void ParseHex(const std::string& hex, float rgba[4]) {
    rgba[0] = 1.0f; rgba[1] = 1.0f; rgba[2] = 1.0f; rgba[3] = 1.0f;
    if (hex.size() >= 7 && hex[0] == '#') {
        try {
            int r = std::stoi(hex.substr(1, 2), nullptr, 16);
            int g = std::stoi(hex.substr(3, 2), nullptr, 16);
            int b = std::stoi(hex.substr(5, 2), nullptr, 16);
            rgba[0] = r / 255.0f;
            rgba[1] = g / 255.0f;
            rgba[2] = b / 255.0f;
            if (hex.size() >= 9) {
                int a = std::stoi(hex.substr(7, 2), nullptr, 16);
                rgba[3] = a / 255.0f;
            }
        } catch (...) {}
    }
}

#if defined(_WIN32)
std::string FindFontInRegistry(
    HKEY root_key,
    const std::string& target_name,
    const std::vector<std::string>& font_dirs) {
    HKEY h_key = nullptr;
    if (RegOpenKeyExA(
            root_key,
            "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
            0, KEY_READ, &h_key) != ERROR_SUCCESS) {
        return "";
    }

    char val_name[512]{};
    BYTE val_data[512]{};
    DWORD val_name_len = sizeof(val_name);
    DWORD val_data_len = sizeof(val_data);
    DWORD type = 0;
    DWORD index = 0;

    std::string matched_file;
    while (RegEnumValueA(
               h_key, index, val_name, &val_name_len,
               nullptr, &type, val_data,
               &val_data_len) == ERROR_SUCCESS) {
        std::string entry_lower(val_name);
        std::transform(
            entry_lower.begin(), entry_lower.end(),
            entry_lower.begin(), ::tolower);

        if (entry_lower == target_name ||
            (entry_lower.rfind(target_name, 0) == 0 &&
             (entry_lower.size() == target_name.size() ||
              entry_lower[target_name.size()] == ' ' ||
              entry_lower[target_name.size()] == '(' ||
              entry_lower[target_name.size()] == '&'))) {
            matched_file = reinterpret_cast<char*>(val_data);
            break;
        }

        index++;
        val_name_len = sizeof(val_name);
        val_data_len = sizeof(val_data);
    }
    RegCloseKey(h_key);

    if (matched_file.empty()) {
        return "";
    }
    if (std::filesystem::exists(matched_file)) {
        return matched_file;
    }
    for (const auto& dir : font_dirs) {
        std::string full_path = dir + matched_file;
        if (std::filesystem::exists(full_path)) {
            return full_path;
        }
    }
    return "";
}

std::vector<uint8_t> LoadFontDataViaGDI(
    const std::string& font_name,
    bool bold = false,
    bool italic = false) {
    std::vector<uint8_t> buffer;
    HDC hdc = CreateCompatibleDC(nullptr);
    if (!hdc) return buffer;

    HFONT hFont = CreateFontA(
        0, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic ? TRUE : FALSE,
        FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        font_name.c_str());
    if (hFont) {
        HGDIOBJ old = SelectObject(hdc, hFont);
        DWORD size = GetFontData(hdc, 0, 0, nullptr, 0);
        if (size != GDI_ERROR && size > 0) {
            buffer.resize(size);
            DWORD read = GetFontData(hdc, 0, 0, buffer.data(), size);
            if (read == GDI_ERROR || read != size) {
                buffer.clear();
            }
        }
        SelectObject(hdc, old);
        DeleteObject(hFont);
    }
    DeleteDC(hdc);
    return buffer;
}
#endif

}  // namespace

std::string FontRenderer::default_font_ = "default";
std::unordered_map<std::string, std::unique_ptr<BakedGlyphFont>>
    FontRenderer::font_cache_;
std::mutex FontRenderer::font_mutex_;
int FontRenderer::instance_count_ = 0;

FontRenderer::FontRenderer() {
    std::lock_guard<std::mutex> lock(font_mutex_);
    ++instance_count_;
}

FontRenderer::~FontRenderer() {
    if (fallback_texture_id_ != 0) {
        glDeleteTextures(1, &fallback_texture_id_);
        fallback_texture_id_ = 0;
    }
    std::lock_guard<std::mutex> lock(font_mutex_);
    if (--instance_count_ <= 0) {
        instance_count_ = 0;
        for (auto& [name, font] : font_cache_) {
            if (font && font->texture_id != 0) {
                glDeleteTextures(1, &font->texture_id);
                font->texture_id = 0;
            }
        }
        font_cache_.clear();
    }
}

void FontRenderer::SetDefaultFont(const std::string& font_name) {
    std::lock_guard<std::mutex> lock(font_mutex_);
    default_font_ = font_name;
}

const std::string& FontRenderer::GetDefaultFont() {
    std::lock_guard<std::mutex> lock(font_mutex_);
    return default_font_;
}

std::string FontRenderer::ResolveFontPath(
    const std::string& font_name,
    bool bold,
    bool italic) {
    if (font_name.empty() || font_name == "default") {
        return "";
    }

    namespace fs = std::filesystem;

    auto strip_regular_suffix = [](const std::string& name) -> std::string {
        for (const char* sfx : {"-Regular", " Regular", "_Regular"}) {
            const size_t len = std::string_view(sfx).size();
            if (name.size() > len &&
                name.compare(name.size() - len, len, sfx) == 0) {
                return name.substr(0, name.size() - len);
            }
        }
        return name;
    };

    std::vector<std::string> candidate_names;
    if (!bold && !italic) {
        candidate_names.push_back(font_name);
    } else {
        const std::string base = strip_regular_suffix(font_name);
        std::vector<std::string> suffixes;
        if (bold && italic) {
            suffixes = {
                "-BoldItalic", " Bold Italic", "-BoldOblique",
                " Bold Oblique", "_BoldItalic"
            };
        } else if (bold) {
            suffixes = {"-Bold", " Bold", "_Bold"};
        } else {
            suffixes = {
                "-Italic", " Italic", "-Oblique", " Oblique", "_Italic"
            };
        }
        for (const auto& sfx : suffixes) {
            candidate_names.push_back(font_name + sfx);
            if (base != font_name) {
                candidate_names.push_back(base + sfx);
            }
        }
    }

    const std::vector<std::string> font_dirs = {
        "./",
        "fonts/",
        "../fonts/",
        "../../fonts/"
    };

    for (const auto& cand : candidate_names) {
        if (!bold && !italic && fs::exists(cand)) {
            return cand;
        }
        for (const auto& dir : font_dirs) {
            if (fs::exists(dir + cand)) {
                return dir + cand;
            }
            if (fs::exists(dir + cand + ".ttf")) {
                return dir + cand + ".ttf";
            }
            if (fs::exists(dir + cand + ".otf")) {
                return dir + cand + ".otf";
            }
        }
    }

#if defined(_WIN32)
    std::vector<std::string> sys_font_dirs;
    char win_dir[MAX_PATH]{};
    if (GetWindowsDirectoryA(win_dir, MAX_PATH) > 0) {
        sys_font_dirs.push_back(std::string(win_dir) + "\\Fonts\\");
    }
    char local_app_data[MAX_PATH]{};
    if (GetEnvironmentVariableA(
            "LOCALAPPDATA", local_app_data, MAX_PATH) > 0) {
        sys_font_dirs.push_back(
            std::string(local_app_data) + "\\Microsoft\\Windows\\Fonts\\");
    }

    for (const auto& dir : sys_font_dirs) {
        for (const auto& cand : candidate_names) {
            if (fs::exists(dir + cand)) {
                return dir + cand;
            }
            if (fs::exists(dir + cand + ".ttf")) {
                return dir + cand + ".ttf";
            }
            if (fs::exists(dir + cand + ".otf")) {
                return dir + cand + ".otf";
            }
        }
    }

    if (!sys_font_dirs.empty()) {
        std::string target_name = font_name;
        if (bold && italic) {
            target_name += " bold italic";
        } else if (bold) {
            target_name += " bold";
        } else if (italic) {
            target_name += " italic";
        }
        std::transform(
            target_name.begin(), target_name.end(),
            target_name.begin(), ::tolower);

        std::string reg_match = FindFontInRegistry(
            HKEY_CURRENT_USER, target_name, sys_font_dirs);
        if (!reg_match.empty()) {
            return reg_match;
        }
        reg_match = FindFontInRegistry(
            HKEY_LOCAL_MACHINE, target_name, sys_font_dirs);
        if (!reg_match.empty()) {
            return reg_match;
        }
    }
#endif

    return "";
}

BakedGlyphFont* FontRenderer::GetOrLoadFontLocked(
    const std::string& font_name,
    bool bold,
    bool italic) {
    std::string effective_name =
        (font_name.empty() || font_name == "default")
            ? default_font_
            : font_name;

    if (effective_name.empty() || effective_name == "default") {
        return nullptr;
    }

    const std::string cache_key =
        effective_name + (bold ? "#B" : "") + (italic ? "#I" : "");
    auto it = font_cache_.find(cache_key);
    if (it != font_cache_.end()) {
        return (it->second && it->second->is_valid) ? it->second.get() : nullptr;
    }

    BakedGlyphFont* reg_font = nullptr;
    if (bold || italic) {
        reg_font = GetOrLoadFontLocked(effective_name, false, false);
    }

    std::vector<uint8_t> buffer;
    bool synthetic_bold = false;
    bool synthetic_italic = false;

    std::string resolved_path = ResolveFontPath(effective_name, bold, italic);
    if (!resolved_path.empty()) {
        std::ifstream file(resolved_path, std::ios::binary | std::ios::ate);
        if (file.is_open()) {
            std::streamsize size = file.tellg();
            if (size > 0) {
                file.seekg(0, std::ios::beg);
                buffer.resize(static_cast<size_t>(size));
                if (!file.read(
                        reinterpret_cast<char*>(buffer.data()), size)) {
                    buffer.clear();
                }
            }
        }
    }

#if defined(_WIN32)
    if (buffer.empty()) {
        buffer = LoadFontDataViaGDI(effective_name, bold, italic);
        if (!buffer.empty() && (bold || italic) && reg_font != nullptr) {
            if (buffer == reg_font->font_data) {
                synthetic_bold = bold;
                synthetic_italic = italic;
            } else if (bold && italic) {
                BakedGlyphFont* bold_only =
                    GetOrLoadFontLocked(effective_name, true, false);
                BakedGlyphFont* italic_only =
                    GetOrLoadFontLocked(effective_name, false, true);
                if (bold_only != nullptr && buffer == bold_only->font_data) {
                    synthetic_italic = true;
                } else if (italic_only != nullptr &&
                           buffer == italic_only->font_data) {
                    synthetic_bold = true;
                }
            }
        }
    }
#endif

    if (buffer.empty() && (bold || italic) && reg_font != nullptr &&
        !reg_font->font_data.empty()) {
        buffer = reg_font->font_data;
        synthetic_bold = bold;
        synthetic_italic = italic;
    }

    if (buffer.empty()) {
        auto invalid_font = std::make_unique<BakedGlyphFont>();
        invalid_font->is_valid = false;
        font_cache_[cache_key] = std::move(invalid_font);
        return nullptr;
    }

    auto font = std::make_unique<BakedGlyphFont>();
    font->font_data = std::move(buffer);

    stbtt_fontinfo info{};
    const int offset =
        (font->font_data.size() >= 12)
            ? stbtt_GetFontOffsetForIndex(font->font_data.data(), 0)
            : -1;
    bool has_valid_sfnt_header = false;
    if (offset >= 0 &&
        static_cast<size_t>(offset) + 12 <= font->font_data.size()) {
        const size_t off = static_cast<size_t>(offset);
        const size_t num_tables =
            (static_cast<size_t>(font->font_data[off + 4]) << 8) |
            static_cast<size_t>(font->font_data[off + 5]);
        has_valid_sfnt_header =
            off + 12 + num_tables * 16 <= font->font_data.size();
    }
    const bool initialized =
        has_valid_sfnt_header &&
        stbtt_InitFont(&info, font->font_data.data(), offset) != 0;
    const bool valid_tables =
        initialized &&
        info.data != nullptr &&
        info.numGlyphs > 0 &&
        info.index_map >= 0 &&
        static_cast<size_t>(info.index_map) + 4 <= font->font_data.size();
    if (!valid_tables) {
        auto invalid_font = std::make_unique<BakedGlyphFont>();
        invalid_font->is_valid = false;
        font_cache_[cache_key] = std::move(invalid_font);
        return nullptr;
    }

    font->baked_size = 64.0f;
    font->tex_width = 1024;
    font->tex_height = 1024;
    font->synthetic_bold = synthetic_bold;
    font->synthetic_italic = synthetic_italic;

    int ascent = 0;
    int descent = 0;
    int line_gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
    float scale = stbtt_ScaleForPixelHeight(&info, font->baked_size);
    font->ascent = static_cast<float>(ascent) * scale;
    font->descent = static_cast<float>(descent) * scale;
    font->line_gap = static_cast<float>(line_gap) * scale;
    font->info = info;
    font->info_scale = scale;
    font->rgba_pixels.resize(
        static_cast<size_t>(font->tex_width) * font->tex_height * 4, 0);
    font->is_valid = true;

    for (uint32_t cp = 32; cp <= 126; ++cp) {
        GetOrRasterizeGlyphLocked(*font, cp);
    }

    BakedGlyphFont* result = font.get();
    font_cache_[cache_key] = std::move(font);
    return result;
}

const stbtt_bakedchar* FontRenderer::GetOrRasterizeGlyphLocked(
    BakedGlyphFont& font,
    uint32_t codepoint) {
    auto existing = font.glyphs.find(codepoint);
    if (existing != font.glyphs.end()) {
        return &existing->second;
    }

    const stbtt_fontinfo* active_info = &font.info;
    float active_scale = font.info_scale;
    int active_cp = static_cast<int>(codepoint);

    int glyph_idx = stbtt_FindGlyphIndex(active_info, active_cp);
    if (glyph_idx == 0 && codepoint >= 128) {
        static constexpr const char* const kFallbackFonts[] = {
            "Segoe UI Symbol",
            "Segoe UI",
            "Arial"
        };
        for (const char* fb_name : kFallbackFonts) {
            BakedGlyphFont* fb = GetOrLoadFontLocked(fb_name);
            if (fb != nullptr && fb != &font) {
                int fb_idx = stbtt_FindGlyphIndex(&fb->info, active_cp);
                if (fb_idx != 0) {
                    active_info = &fb->info;
                    active_scale = stbtt_ScaleForPixelHeight(
                        active_info, font.baked_size);
                    glyph_idx = fb_idx;
                    break;
                }
            }
        }
    }
    if (glyph_idx == 0 && codepoint != '?') {
        active_info = &font.info;
        active_scale = font.info_scale;
        active_cp = '?';
    }

    int advance = 0;
    int lsb = 0;
    stbtt_GetCodepointHMetrics(active_info, active_cp, &advance, &lsb);

    int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    stbtt_GetCodepointBitmapBox(
        active_info, active_cp, active_scale, active_scale,
        &ix0, &iy0, &ix1, &iy1);

    const int bold_px = font.synthetic_bold
        ? std::max(1, static_cast<int>(std::ceil(font.baked_size * 0.045f)))
        : 0;

    stbtt_bakedchar b{};
    b.xadvance = static_cast<float>(advance) * active_scale +
                 static_cast<float>(bold_px);
    b.xoff = static_cast<float>(ix0);
    b.yoff = static_cast<float>(iy0);

    const int gw = ix1 - ix0;
    const int gh = iy1 - iy0;
    const int out_gw = gw + bold_px;
    if (gw > 0 && gh > 0 && !font.rgba_pixels.empty()) {
        if (font.pack_x + out_gw + kGlyphAtlasPadding > font.tex_width) {
            font.pack_x = kGlyphAtlasPadding;
            font.pack_y += font.pack_row_h + kGlyphAtlasPadding;
            font.pack_row_h = 0;
        }
        if (font.pack_y + gh + kGlyphAtlasPadding <= font.tex_height) {
            std::vector<uint8_t> mono(static_cast<size_t>(gw) * gh, 0);
            stbtt_MakeCodepointBitmap(
                active_info, mono.data(), gw, gh, gw,
                active_scale, active_scale, active_cp);
            for (int row = 0; row < gh; ++row) {
                for (int col = 0; col < out_gw; ++col) {
                    uint8_t alpha = 0;
                    for (int dx = 0; dx <= bold_px; ++dx) {
                        const int src_col = col - dx;
                        if (src_col >= 0 && src_col < gw) {
                            alpha = std::max(
                                alpha,
                                mono[static_cast<size_t>(row) * gw + src_col]);
                        }
                    }
                    const size_t dst =
                        (static_cast<size_t>(font.pack_y + row) *
                             font.tex_width +
                         (font.pack_x + col)) * 4;
                    font.rgba_pixels[dst + 0] = 255;
                    font.rgba_pixels[dst + 1] = 255;
                    font.rgba_pixels[dst + 2] = 255;
                    font.rgba_pixels[dst + 3] = alpha;
                }
            }
            b.x0 = static_cast<unsigned short>(font.pack_x);
            b.y0 = static_cast<unsigned short>(font.pack_y);
            b.x1 = static_cast<unsigned short>(font.pack_x + out_gw);
            b.y1 = static_cast<unsigned short>(font.pack_y + gh);
            font.pack_x += out_gw + kGlyphAtlasPadding;
            font.pack_row_h = std::max(font.pack_row_h, gh);
            font.texture_dirty = true;
        }
    }

    auto [ins_it, _] = font.glyphs.emplace(codepoint, b);
    return &ins_it->second;
}

void FontRenderer::EnsureTextureUploaded(BakedGlyphFont& font) {
    if (font.rgba_pixels.empty()) return;
    const GlGenerateMipmapFn gen_mipmap = ResolveGlGenerateMipmap();
    if (font.texture_id == 0) {
        glGenTextures(1, &font.texture_id);
        glBindTexture(GL_TEXTURE_2D, font.texture_id);
        glTexParameteri(
            GL_TEXTURE_2D,
            GL_TEXTURE_MIN_FILTER,
            gen_mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glTexImage2D(
            GL_TEXTURE_2D, 0, GL_RGBA,
            font.tex_width, font.tex_height, 0,
            GL_RGBA, GL_UNSIGNED_BYTE, font.rgba_pixels.data());
        if (gen_mipmap) {
            gen_mipmap(GL_TEXTURE_2D);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        font.texture_dirty = false;
    } else if (font.texture_dirty) {
        glBindTexture(GL_TEXTURE_2D, font.texture_id);
        glTexSubImage2D(
            GL_TEXTURE_2D, 0, 0, 0,
            font.tex_width, font.tex_height,
            GL_RGBA, GL_UNSIGNED_BYTE, font.rgba_pixels.data());
        if (gen_mipmap) {
            gen_mipmap(GL_TEXTURE_2D);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        font.texture_dirty = false;
    }
}

void FontRenderer::EnsureFallbackTextureInitialized() {
    if (fallback_initialized_) return;

    constexpr int kTexWidth = 128;
    constexpr int kTexHeight = 128;
    std::vector<uint8_t> pixels(kTexWidth * kTexHeight * 4, 0);

    for (int char_idx = 0; char_idx < 95; ++char_idx) {
        int cell_x = (char_idx % 16) * 8;
        int cell_y = (char_idx / 16) * 8;

        for (int row = 0; row < 8; ++row) {
            uint8_t bits = kFont8x8[char_idx][row];
            for (int col = 0; col < 8; ++col) {
                if ((bits >> (7 - col)) & 1) {
                    int px = cell_x + col;
                    int py = cell_y + row;
                    int offset = (py * kTexWidth + px) * 4;
                    pixels[offset + 0] = 255;
                    pixels[offset + 1] = 255;
                    pixels[offset + 2] = 255;
                    pixels[offset + 3] = 255;
                }
            }
        }
    }

    glGenTextures(1, &fallback_texture_id_);
    glBindTexture(GL_TEXTURE_2D, fallback_texture_id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA,
        kTexWidth, kTexHeight, 0,
        GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    glBindTexture(GL_TEXTURE_2D, 0);
    fallback_initialized_ = true;
}

std::vector<uint32_t> FontRenderer::DecodeUtf8(std::string_view text) {
    std::vector<uint32_t> codepoints;
    codepoints.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        const uint8_t b0 = static_cast<uint8_t>(text[i]);
        if (b0 < 0x80) {
            codepoints.push_back(b0);
            ++i;
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[i + 1]);
            if ((b1 & 0xC0) == 0x80) {
                const uint32_t cp =
                    ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
                codepoints.push_back(cp >= 0x80 ? cp : 0xFFFDu);
                i += 2;
            } else {
                codepoints.push_back(0xFFFDu);
                ++i;
            }
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[i + 1]);
            const uint8_t b2 = static_cast<uint8_t>(text[i + 2]);
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                const uint32_t cp =
                    ((b0 & 0x0Fu) << 12) |
                    ((b1 & 0x3Fu) << 6) |
                    (b2 & 0x3Fu);
                codepoints.push_back(cp >= 0x800 ? cp : 0xFFFDu);
                i += 3;
            } else {
                codepoints.push_back(0xFFFDu);
                ++i;
            }
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[i + 1]);
            const uint8_t b2 = static_cast<uint8_t>(text[i + 2]);
            const uint8_t b3 = static_cast<uint8_t>(text[i + 3]);
            if ((b1 & 0xC0) == 0x80 &&
                (b2 & 0xC0) == 0x80 &&
                (b3 & 0xC0) == 0x80) {
                const uint32_t cp =
                    ((b0 & 0x07u) << 18) |
                    ((b1 & 0x3Fu) << 12) |
                    ((b2 & 0x3Fu) << 6) |
                    (b3 & 0x3Fu);
                codepoints.push_back(
                    (cp >= 0x10000 && cp <= 0x10FFFF) ? cp : 0xFFFDu);
                i += 4;
            } else {
                codepoints.push_back(0xFFFDu);
                ++i;
            }
        } else {
            codepoints.push_back(0xFFFDu);
            ++i;
        }
    }
    return codepoints;
}

float FontRenderer::MeasureText(
    const std::string& text,
    const std::string& font_name,
    float font_size_px,
    bool bold,
    bool italic) {
    if (text.empty() || font_size_px <= 0.0f) return 0.0f;

    const std::vector<uint32_t> codepoints = DecodeUtf8(text);

    std::lock_guard<std::mutex> lock(font_mutex_);
    std::string font_to_use =
        (font_name.empty() || font_name == "default")
            ? default_font_
            : font_name;

    BakedGlyphFont* font = GetOrLoadFontLocked(font_to_use, bold, italic);
    if (font != nullptr && font->is_valid) {
        float scale = font_size_px / font->baked_size;
        float total_w = 0.0f;
        for (uint32_t cp : codepoints) {
            const uint32_t key = (cp < 32) ? ' ' : cp;
            const stbtt_bakedchar* b = GetOrRasterizeGlyphLocked(*font, key);
            if (b != nullptr) {
                total_w += b->xadvance * scale;
            }
        }
        return total_w;
    }

    const float bold_offset =
        bold ? std::max(1.0f, font_size_px * 0.045f) : 0.0f;
    return static_cast<float>(codepoints.size()) *
           (font_size_px * 0.60f + bold_offset);
}

float FontRenderer::MeasureTextWidth(
    const std::string& text,
    const std::string& font_name,
    float font_size_px,
    bool bold,
    bool italic) {
    return MeasureText(text, font_name, font_size_px, bold, italic);
}

void FontRenderer::ComputeBrightenedColor(
    const float base_color[4],
    float px,
    int64_t current_time_ms,
    float out_color[4]) {
    constexpr float kSpeedPxPerMs = 0.15f;
    constexpr float kPeriodPx = 180.0f;
    constexpr float kBandWidthPx = 70.0f;
    constexpr float kPi = 3.14159265358979323846f;

    const float wave_pos =
        static_cast<float>(current_time_ms) * kSpeedPxPerMs;
    float rel_x = std::fmod(px - wave_pos, kPeriodPx);
    if (rel_x < 0.0f) {
        rel_x += kPeriodPx;
    }

    float factor = 0.0f;
    if (rel_x < kBandWidthPx) {
        factor = 0.5f * (1.0f - std::cos((rel_x / kBandWidthPx) * 2.0f * kPi));
    }

    const float bright_mult = 1.0f + 0.60f * factor;
    const float bright_add  = 0.35f * factor;

    out_color[0] = std::min(1.0f, base_color[0] * bright_mult + bright_add);
    out_color[1] = std::min(1.0f, base_color[1] * bright_mult + bright_add);
    out_color[2] = std::min(1.0f, base_color[2] * bright_mult + bright_add);
    out_color[3] = base_color[3];
}

void FontRenderer::DrawStringQuadsTTF(
    BakedGlyphFont& font,
    const std::string& text,
    float x,
    float y,
    float font_size_px,
    const float color_rgba[4],
    float tilt_deg,
    const std::array<float, 4>& container_rect,
    bool rapid_fire_effect,
    int64_t current_time_ms) {
    const std::vector<uint32_t> codepoints = DecodeUtf8(text);
    std::vector<stbtt_bakedchar> glyphs;
    glyphs.reserve(codepoints.size());
    {
        std::lock_guard<std::mutex> lock(font_mutex_);
        for (uint32_t cp : codepoints) {
            const uint32_t key = (cp < 32) ? ' ' : cp;
            const stbtt_bakedchar* b = GetOrRasterizeGlyphLocked(font, key);
            glyphs.push_back(b != nullptr ? *b : stbtt_bakedchar{});
        }
    }

    EnsureTextureUploaded(font);
    if (font.texture_id == 0) {
        DrawStringQuadsFallback(
            text, x, y, font_size_px, color_rgba, tilt_deg, container_rect,
            rapid_fire_effect, current_time_ms);
        return;
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, font.texture_id);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    const float scale = font_size_px / font.baked_size;
    const float baseline_y = y + (font.ascent * scale);

    const bool has_tilt = (
        tilt_deg != 0.0f &&
        container_rect[2] > 0.0f &&
        container_rect[3] > 0.0f);

    const float cx0 = container_rect[0];
    const float cy0 = container_rect[1];
    const float cw  = container_rect[2];
    const float ch  = container_rect[3];
    const float cx_center = cx0 + cw * 0.5f;

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    float dx = 0.0f;
    if (has_tilt) {
        dx = ch * std::tan(tilt_deg * kDegToRad);
        dx = std::clamp(dx, -cw * 0.45f, cw * 0.45f);
    }

    auto TransformVertex = [&](float vx, float vy) -> std::pair<float, float> {
        if (!has_tilt) return {vx, vy};
        float t = std::clamp((vy - cy0) / ch, 0.0f, 1.0f);
        float s = 1.0f - (1.0f - t) * (2.0f * dx / cw);
        float nx = cx_center + (vx - cx_center) * s;
        float ny = (cy0 + ch) - ((cy0 + ch) - vy) * s;
        return {nx, ny};
    };

    auto GetAlphaScale = [&](float vy) -> float {
        if (!has_tilt) return 1.0f;
        float t = (vy - cy0) / ch;
        if (t < 0.25f) {
            return std::clamp(t / 0.25f, 0.0f, 1.0f);
        }
        return 1.0f;
    };

    glBegin(GL_QUADS);
    float cur_x = x;
    const float ipw = 1.0f / font.tex_width;
    const float iph = 1.0f / font.tex_height;

    for (const auto& b : glyphs) {

        float glyph_w = static_cast<float>(b.x1 - b.x0) * scale;
        float glyph_h = static_cast<float>(b.y1 - b.y0) * scale;

        float qx0 = cur_x + b.xoff * scale;
        float qy0 = baseline_y + b.yoff * scale;
        float qx1 = qx0 + glyph_w;
        float qy1 = qy0 + glyph_h;

        float shear_top = 0.0f;
        float shear_bot = 0.0f;
        if (font.synthetic_italic) {
            constexpr float kItalicShear = 0.22f;
            shear_top = (baseline_y - qy0) * kItalicShear;
            shear_bot = (baseline_y - qy1) * kItalicShear;
        }

        float u0 = b.x0 * ipw;
        float v0 = b.y0 * iph;
        float u1 = b.x1 * ipw;
        float v1 = b.y1 * iph;

        auto [x0, y0] = TransformVertex(qx0 + shear_top, qy0);
        auto [x1, y1] = TransformVertex(qx1 + shear_top, qy0);
        auto [x2, y2] = TransformVertex(qx1 + shear_bot, qy1);
        auto [x3, y3] = TransformVertex(qx0 + shear_bot, qy1);

        float eff_color_left[4]{};
        float eff_color_right[4]{};
        if (rapid_fire_effect) {
            ComputeBrightenedColor(
                color_rgba, qx0, current_time_ms, eff_color_left);
            ComputeBrightenedColor(
                color_rgba, qx1, current_time_ms, eff_color_right);
        } else {
            for (int i = 0; i < 4; ++i) {
                eff_color_left[i] = color_rgba[i];
                eff_color_right[i] = color_rgba[i];
            }
        }

        const float alpha_top_left = eff_color_left[3] * GetAlphaScale(qy0);
        const float alpha_bot_left = eff_color_left[3] * GetAlphaScale(qy1);
        const float alpha_top_right = eff_color_right[3] * GetAlphaScale(qy0);
        const float alpha_bot_right = eff_color_right[3] * GetAlphaScale(qy1);

        // Vertex 0: top-left
        glColor4f(
            eff_color_left[0], eff_color_left[1], eff_color_left[2],
            alpha_top_left);
        glTexCoord2f(u0, v0); glVertex2f(x0, y0);

        // Vertex 1: top-right
        glColor4f(
            eff_color_right[0], eff_color_right[1], eff_color_right[2],
            alpha_top_right);
        glTexCoord2f(u1, v0); glVertex2f(x1, y1);

        // Vertex 2: bottom-right
        glColor4f(
            eff_color_right[0], eff_color_right[1], eff_color_right[2],
            alpha_bot_right);
        glTexCoord2f(u1, v1); glVertex2f(x2, y2);

        // Vertex 3: bottom-left
        glColor4f(
            eff_color_left[0], eff_color_left[1], eff_color_left[2],
            alpha_bot_left);
        glTexCoord2f(u0, v1); glVertex2f(x3, y3);

        cur_x += b.xadvance * scale;
    }
    glEnd();

    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void FontRenderer::DrawStringQuadsFallback(
    const std::string& text,
    float x,
    float y,
    float font_size_px,
    const float color_rgba[4],
    float tilt_deg,
    const std::array<float, 4>& container_rect,
    bool rapid_fire_effect,
    int64_t current_time_ms,
    bool bold,
    bool italic) {
    EnsureFallbackTextureInitialized();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, fallback_texture_id_);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    const float char_w = font_size_px * 0.60f;
    const float char_h = font_size_px;
    const float bold_offset =
        bold ? std::max(1.0f, font_size_px * 0.045f) : 0.0f;
    const float char_advance = char_w + bold_offset;
    float shear_top = 0.0f;
    float shear_bot = 0.0f;
    if (italic) {
        constexpr float kItalicShear = 0.22f;
        const float baseline_y = y + char_h * 0.85f;
        shear_top = (baseline_y - y) * kItalicShear;
        shear_bot = (baseline_y - (y + char_h)) * kItalicShear;
    }

    const bool has_tilt = (
        tilt_deg != 0.0f &&
        container_rect[2] > 0.0f &&
        container_rect[3] > 0.0f);

    const float cx0 = container_rect[0];
    const float cy0 = container_rect[1];
    const float cw  = container_rect[2];
    const float ch  = container_rect[3];
    const float cx_center = cx0 + cw * 0.5f;

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    float dx = 0.0f;
    if (has_tilt) {
        dx = ch * std::tan(tilt_deg * kDegToRad);
        dx = std::clamp(dx, -cw * 0.45f, cw * 0.45f);
    }

    auto TransformVertex = [&](float vx, float vy) -> std::pair<float, float> {
        if (!has_tilt) return {vx, vy};
        float t = std::clamp((vy - cy0) / ch, 0.0f, 1.0f);
        float s = 1.0f - (1.0f - t) * (2.0f * dx / cw);
        float nx = cx_center + (vx - cx_center) * s;
        float ny = (cy0 + ch) - ((cy0 + ch) - vy) * s;
        return {nx, ny};
    };

    auto GetAlphaScale = [&](float vy) -> float {
        if (!has_tilt) return 1.0f;
        float t = (vy - cy0) / ch;
        if (t < 0.25f) {
            return std::clamp(t / 0.25f, 0.0f, 1.0f);
        }
        return 1.0f;
    };

    const std::vector<uint32_t> codepoints = DecodeUtf8(text);
    glBegin(GL_QUADS);
    float cur_x = x;
    for (uint32_t cp : codepoints) {
        uint32_t c = cp;
        if (c < 32) {
            c = ' ';
        } else if (c > 126) {
            c = '?';
        }
        int char_idx = static_cast<int>(c) - 32;
        int col = char_idx % 16;
        int row = char_idx / 16;

        float u0 = (col * 8.0f) / 128.0f;
        float v0 = (row * 8.0f) / 128.0f;
        float u1 = ((col + 1) * 8.0f) / 128.0f;
        float v1 = ((row + 1) * 8.0f) / 128.0f;

        auto emit_fallback_quad = [&](float qx) {
            auto [x0, y0] = TransformVertex(qx + shear_top, y);
            auto [x1, y1] = TransformVertex(qx + char_w + shear_top, y);
            auto [x2, y2] = TransformVertex(qx + char_w + shear_bot, y + char_h);
            auto [x3, y3] = TransformVertex(qx + shear_bot, y + char_h);

            float eff_color_left[4]{};
            float eff_color_right[4]{};
            if (rapid_fire_effect) {
                ComputeBrightenedColor(
                    color_rgba, qx, current_time_ms, eff_color_left);
                ComputeBrightenedColor(
                    color_rgba, qx + char_w, current_time_ms, eff_color_right);
            } else {
                for (int i = 0; i < 4; ++i) {
                    eff_color_left[i] = color_rgba[i];
                    eff_color_right[i] = color_rgba[i];
                }
            }

            const float alpha_top_left = eff_color_left[3] * GetAlphaScale(y);
            const float alpha_bot_left =
                eff_color_left[3] * GetAlphaScale(y + char_h);
            const float alpha_top_right = eff_color_right[3] * GetAlphaScale(y);
            const float alpha_bot_right =
                eff_color_right[3] * GetAlphaScale(y + char_h);

            // Vertex 0: top-left
            glColor4f(
                eff_color_left[0], eff_color_left[1], eff_color_left[2],
                alpha_top_left);
            glTexCoord2f(u0, v0); glVertex2f(x0, y0);

            // Vertex 1: top-right
            glColor4f(
                eff_color_right[0], eff_color_right[1], eff_color_right[2],
                alpha_top_right);
            glTexCoord2f(u1, v0); glVertex2f(x1, y1);

            // Vertex 2: bottom-right
            glColor4f(
                eff_color_right[0], eff_color_right[1], eff_color_right[2],
                alpha_bot_right);
            glTexCoord2f(u1, v1); glVertex2f(x2, y2);

            // Vertex 3: bottom-left
            glColor4f(
                eff_color_left[0], eff_color_left[1], eff_color_left[2],
                alpha_bot_left);
            glTexCoord2f(u0, v1); glVertex2f(x3, y3);
        };

        emit_fallback_quad(cur_x);
        if (bold) {
            emit_fallback_quad(cur_x + bold_offset);
        }

        cur_x += char_advance;
    }
    glEnd();

    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void FontRenderer::ComputeEffectiveColor(
    const std::string& hex_color,
    float opacity,
    float out_rgba[4]) {
    ParseHex(hex_color, out_rgba);
    out_rgba[3] *= std::clamp(opacity, 0.0f, 1.0f);
}

float FontRenderer::ComputeOutlineRadius(float font_size_px) {
    return std::clamp(font_size_px * 0.06f, 1.0f, 3.0f);
}

std::array<std::array<float, 2>, 8> FontRenderer::ComputeOutlineOffsets(
    float font_size_px) {
    return ComputeOutlineOffsetsForRadius(ComputeOutlineRadius(font_size_px));
}

std::array<std::array<float, 2>, 8>
FontRenderer::ComputeOutlineOffsetsForRadius(float radius_px) {
    const float d = std::max(0.0f, radius_px);
    const float diag = d * kInvSqrt2;
    return {{
        {-d, 0.0f},
        {d, 0.0f},
        {0.0f, -d},
        {0.0f, d},
        {-diag, -diag},
        {diag, -diag},
        {-diag, diag},
        {diag, diag},
    }};
}

void FontRenderer::RenderText(
    const RenderCommand& cmd, int64_t current_time_ms) {
    if (cmd.text.empty()) return;

    float text_rgba[4]{};
    ComputeEffectiveColor(cmd.hex_color, cmd.opacity, text_rgba);
    if (text_rgba[3] <= 0.0f) return;

    std::string font_to_use =
        (cmd.font.empty() || cmd.font == "default")
            ? default_font_
            : cmd.font;

    BakedGlyphFont* font = nullptr;
    {
        std::lock_guard<std::mutex> lock(font_mutex_);
        font = GetOrLoadFontLocked(font_to_use, cmd.bold, cmd.italic);
    }
    const float total_w = MeasureText(
        cmd.text, font_to_use, cmd.font_size_px, cmd.bold, cmd.italic);

    float x = cmd.pixel_rect[0];
    if (cmd.alignment == "center") {
        x += std::max(0.0f, (cmd.pixel_rect[2] - total_w) * 0.5f);
    } else if (cmd.alignment == "right") {
        x += std::max(0.0f, cmd.pixel_rect[2] - total_w);
    }

    float y = cmd.pixel_rect[1];
    if (cmd.vertical_alignment == "bottom") {
        y += std::max(0.0f, cmd.pixel_rect[3] - cmd.font_size_px);
    } else if (cmd.vertical_alignment != "top") {
        y += std::max(0.0f, (cmd.pixel_rect[3] - cmd.font_size_px) * 0.5f);
    }

    auto DrawTextVariant = [&](float dx_offset, float dy_offset,
                               const float color[4],
                               bool rapid_fire = false) {
        if (font != nullptr && font->is_valid) {
            DrawStringQuadsTTF(
                *font, cmd.text, x + dx_offset, y + dy_offset, cmd.font_size_px,
                color, cmd.tilt_deg, cmd.container_rect, rapid_fire,
                current_time_ms);
        } else {
            DrawStringQuadsFallback(
                cmd.text, x + dx_offset, y + dy_offset, cmd.font_size_px,
                color, cmd.tilt_deg, cmd.container_rect, rapid_fire,
                current_time_ms, cmd.bold, cmd.italic);
        }
    };

    // 1. Black outline if enabled (8-way radial offsets scaled to font size or
    // explicit outline_size_px)
    const float outline_alpha = std::clamp(cmd.outline_alpha, 0.0f, 1.0f);
    const float outline_radius = (cmd.outline_size_px >= 0.0f)
        ? cmd.outline_size_px
        : ComputeOutlineRadius(cmd.font_size_px);
    if (cmd.black_outline && outline_alpha > 0.0f && outline_radius > 0.0f) {
        const float outline_black[4] = {
            0.0f, 0.0f, 0.0f, text_rgba[3] * outline_alpha};
        const auto offsets = ComputeOutlineOffsetsForRadius(outline_radius);
        for (const auto& offset : offsets) {
            DrawTextVariant(offset[0], offset[1], outline_black, false);
        }
    }

    // 2. Main text (with rapid fire gradient brightening on text pixels)
    DrawTextVariant(0.0f, 0.0f, text_rgba, cmd.rapid_fire_effect);
}

}  // namespace live_renderer
