#include <windows.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Feature.h"
#include "UniText.h"

// The closet and the buffs are drawn with one of the game's bitmap fonts, which holds the Latin letters only: anything else came out
// as an empty box. Such text is drawn from the fonts of Windows instead: GDI paints a letter once, and it is kept as a few plain
// rectangles that the canvas can draw without a texture of its own.
// Plugins/Tahiti/font.txt may name a font to use first, for example: Microsoft YaHei UI

namespace
{
struct Letter
{
    int advance = 0;
    std::vector<uni_rect> rects;
};

constexpr int kShades = 4;
constexpr size_t kMaxLetters = 2048;

HDC s_dc;
std::unordered_map<uint64_t, Letter> s_letters;
std::unordered_map<uint64_t, HFONT> s_fonts;
std::vector<std::wstring> s_names;

std::wstring CustomFont()
{
    std::wstring path = Tbue::DataFolder();
    path += L"font.txt";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    char text[200];
    DWORD size = 0;
    const BOOL ok = ReadFile(file, text, sizeof(text), &size, nullptr);
    CloseHandle(file);
    if (!ok)
        return {};
    DWORD from = size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0, end = from;
    while (end < size && text[end] != '\r' && text[end] != '\n')
        end++;
    wchar_t name[LF_FACESIZE] = {};
    MultiByteToWideChar(CP_UTF8, 0, text + from, static_cast<int>(end - from), name, LF_FACESIZE - 1);
    return name;
}

void LoadNames()
{
    const std::wstring custom = CustomFont();
    if (!custom.empty())
        s_names.push_back(custom);
    s_names.push_back(L"Bahnschrift SemiBold Condensed");  // the closest to the game's own letters; has Cyrillic and Greek
    s_names.push_back(L"Segoe UI Semibold");
    const WORD language = PRIMARYLANGID(GetUserDefaultUILanguage());
    if (language == LANG_JAPANESE)
        s_names.push_back(L"Yu Gothic UI Semibold");  // the same signs are drawn differently in Japan
    s_names.push_back(L"Microsoft YaHei UI");
    s_names.push_back(L"Malgun Gothic");
    s_names.push_back(L"Yu Gothic UI Semibold");
    s_names.push_back(L"Microsoft JhengHei UI");
    s_names.push_back(L"Leelawadee UI");
    s_names.push_back(L"Arial Unicode MS");
    s_names.push_back(L"Noto Sans CJK SC");  // Linux
}

HFONT FontOf(size_t name, int size)
{
    HFONT& font = s_fonts[static_cast<uint64_t>(name) << 32 | static_cast<uint32_t>(size)];
    if (!font)
        font = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, DEFAULT_PITCH, s_names[name].c_str());
    return font;
}

// The first font that has the letter stays selected.
void PickFont(wchar_t letter, int size)
{
    for (size_t i = 0; i < s_names.size(); i++)
    {
        WORD index = 0xFFFF;
        SelectObject(s_dc, FontOf(i, size));
        if (GetGlyphIndicesW(s_dc, &letter, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == 1 && index != 0xFFFF)
            return;
    }
}

bool Paint(wchar_t letter, int size, Letter& out)
{
    PickFont(letter, size);
    SIZE extent;
    TEXTMETRICW metric;
    if (!GetTextExtentPoint32W(s_dc, &letter, 1, &extent) || !GetTextMetricsW(s_dc, &metric))
        return false;
    out.advance = extent.cx;

    const int margin = size / 3, width = extent.cx + margin * 2, height = metric.tmHeight + margin;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(s_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap)
        return false;
    HGDIOBJ old = SelectObject(s_dc, bitmap);
    SetBkMode(s_dc, TRANSPARENT);
    SetTextColor(s_dc, RGB(255, 255, 255));
    ExtTextOutW(s_dc, margin, 0, 0, nullptr, &letter, 1, nullptr);
    GdiFlush();

    // rows of one shade; a row like the one above it makes that one taller. Every font gets the same base line.
    const int down = size - metric.tmAscent;
    const uint32_t* pixel = static_cast<const uint32_t*>(bits);
    std::vector<size_t> open, next;
    for (int y = 0; y < height; y++, pixel += width)
    {
        next.clear();
        for (int x = 0; x < width;)
        {
            const int shade = static_cast<int>((pixel[x] >> 8 & 255) * kShades + 127) / 255;
            int end = x + 1;
            while (end < width && static_cast<int>((pixel[end] >> 8 & 255) * kShades + 127) / 255 == shade)
                end++;
            if (shade)
            {
                const uni_rect rect = { static_cast<short>(x - margin), static_cast<short>(y + down), static_cast<short>(end - x), 1,
                                        static_cast<float>(shade) / kShades };
                size_t found = out.rects.size();
                for (size_t i : open)
                    if (out.rects[i].x == rect.x && out.rects[i].w == rect.w && out.rects[i].alpha == rect.alpha)
                        found = i;
                if (found == out.rects.size())
                    out.rects.push_back(rect);
                else
                    out.rects[found].h++;
                next.push_back(found);
            }
            x = end;
        }
        open.swap(next);
    }
    SelectObject(s_dc, old);
    DeleteObject(bitmap);
    return true;
}
}

int uni_need(const unsigned short* text)
{
    for (; *text; text++)
        if (*text >= 0x370 && (*text < 0x2000 || *text >= 0x2E80))
            return 1;
    return 0;
}

int uni_get(unsigned short letter, int size, uni_glyph* out)
{
    if (size < 6 || size > 200)
        return 0;
    if (!s_dc)
    {
        s_dc = CreateCompatibleDC(nullptr);
        if (!s_dc)
            return 0;
        LoadNames();
    }
    const uint64_t key = static_cast<uint64_t>(size) << 16 | letter;
    auto it = s_letters.find(key);
    if (it == s_letters.end())
    {
        if (s_letters.size() >= kMaxLetters)
            s_letters.clear();
        Letter made;
        if (!Paint(static_cast<wchar_t>(letter), size, made))
            return 0;
        it = s_letters.emplace(key, std::move(made)).first;
    }
    out->advance = it->second.advance;
    out->count = static_cast<int>(it->second.rects.size());
    out->rects = it->second.rects.data();
    return 1;
}
