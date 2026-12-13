#include "brand.h"

#include <cmath>
#include <string>

#include "localization.h"
#include "ui/ui.h"
#include "ui_scale.h"

using UiScale::S;

namespace
{
    constexpr std::uint32_t NAME_HASH = 0x0F7EB598u;

    // each piece's own key, letter by letter
    constexpr std::uint8_t KEY_UI[] = { 0x5C, 0xA3 };
    constexpr std::uint8_t KEY_PRICES[] = { 0x17, 0xE9 };
    constexpr std::uint8_t KEY_UNBOXER[] = { 0xC4 };

    // the whole name once more, its own way (XOR 0x3B): what the notice says when the pieces were changed. volatile (and
    // the pieces too): the optimizer can't put the name together while building - it would sit in the DLL as plain text,
    // and the checks would be decided before the DLL ever runs
    const volatile std::uint8_t BACKUP[] = { 0x0F, 0x7E, 0x79, 0x1A, 0x70 };

    int g_drawnFrame = -1;

    void Append(std::string& out, std::uint64_t piece, const std::uint8_t* key, std::size_t keyLength)
    {
        const std::size_t count = static_cast<std::size_t>(piece & 0xFF);

        for (std::size_t i = 0; i < count && i < keyLength && i < 7; ++i)
            out += static_cast<char>(static_cast<std::uint8_t>(piece >> (8 * (i + 1))) ^ key[i]);
    }

    const std::string& Name()
    {
        static const std::string name = []
        {
            std::string out;
            Append(out, Brand::PieceUi(), KEY_UI, sizeof(KEY_UI));
            Append(out, Brand::PiecePrices(), KEY_PRICES, sizeof(KEY_PRICES));
            Append(out, Brand::PieceUnboxer(), KEY_UNBOXER, sizeof(KEY_UNBOXER));
            return out;
        }();
        return name;
    }

    const std::string& RealName()
    {
        static const std::string name = []
        {
            std::string out;
            for (std::size_t i = 0; i < sizeof(BACKUP); ++i)
                out += static_cast<char>(BACKUP[i] ^ 0x3B);
            return out;
        }();
        return name;
    }

    ImFont* Font()
    {
        return UI::FontSemibold ? UI::FontSemibold : ImGui::GetFont();
    }
}

const char* Brand::Author()
{
    return Name().c_str();
}

const char* Brand::MadeBy()
{
    static const std::string line = "made by " + Name();
    return line.c_str();
}

bool Brand::Intact(std::uint32_t expected)
{
    return expected == NAME_HASH && Hash(Name().c_str()) == NAME_HASH && Hash(RealName().c_str()) == NAME_HASH;
}

float Brand::Draw(ImDrawList* draw, float x, float baseline, float size)
{
    ImFont* font = Font();
    const char* lead = "made by ";
    const float leadWidth = font->CalcTextSizeA(size, FLT_MAX, 0.0f, lead).x;
    const float nameWidth = font->CalcTextSizeA(size, FLT_MAX, 0.0f, Author()).x;

    if (draw)
    {
        const ImFontBaked* baked = font->GetFontBaked(size);
        const float top = baseline - (baked ? baked->Ascent : size * 0.8f);
        draw->AddText(font, size, ImVec2(x, top), UI::Col::TextDim, lead);
        draw->AddText(font, size, ImVec2(x + leadWidth, top), UI::Col::Accent, Author());
        g_drawnFrame = ImGui::GetFrameCount();
    }

    return leadWidth + nameWidth;
}

void Brand::Check(const ImVec2& menuMin, const ImVec2& menuMax, std::uint32_t expected)
{
    if (g_drawnFrame == ImGui::GetFrameCount() && Intact(expected))
        return;

    // across the top of the menu, over everything
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImFont* font = Font();
    const std::string text = std::string(tr("Unofficial copy of Lootline - the original is free, made by")) + " " + RealName();
    const float size = ImGui::GetFontSize();
    const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
    const ImVec2 boxMin(std::floor(menuMin.x + (menuMax.x - menuMin.x - textSize.x) * 0.5f - S(14.0f)), menuMin.y + S(6.0f));
    const ImVec2 boxMax(boxMin.x + textSize.x + S(28.0f), boxMin.y + textSize.y + S(12.0f));
    draw->AddRectFilled(boxMin, boxMax, IM_COL32(150, 28, 36, 245), S(8.0f));
    draw->AddText(font, size, ImVec2(boxMin.x + S(14.0f), boxMin.y + S(6.0f)), IM_COL32_WHITE, text.c_str());
}

void Brand::Watermark(std::uint32_t expected)
{
    if (!ImGui::GetCurrentContext() || Intact(expected))
        return;

    ImFont* font = Font();
    const std::string text = std::string(tr("Unofficial Lootline - made by")) + " " + RealName();
    const float size = ImGui::GetFontSize() * 0.9f;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::GetForegroundDrawList()->AddText(font, size, ImVec2(S(12.0f), display.y - size - S(12.0f)), IM_COL32(255, 255, 255, 170), text.c_str());
}
