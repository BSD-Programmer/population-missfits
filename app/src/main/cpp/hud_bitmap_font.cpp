#include "hud_bitmap_font.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace misfits {
namespace {

constexpr int kGlyphCols = 5;
constexpr int kGlyphRows = 7;

uint8_t glyphRowBits(char ch, int row) {
    static const struct GlyphRow {
        char ch;
        uint8_t rows[kGlyphRows];
    } kTable[] = {
        {' ', {0, 0, 0, 0, 0, 0, 0}},
        {'-', {0, 0, 0, 0x1F, 0, 0, 0}},
        {':', {0, 0x04, 0, 0x04, 0, 0, 0}},
        {'/', {0x01, 0x02, 0x04, 0x08, 0x10, 0, 0}},
        {'(', {0x04, 0x08, 0x10, 0x10, 0x08, 0x04, 0}},
        {')', {0x10, 0x08, 0x04, 0x04, 0x08, 0x10, 0}},
        {'+', {0, 0x04, 0x1F, 0x04, 0, 0, 0}},
        {'.', {0, 0, 0, 0, 0, 0x04, 0}},
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
        {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}},
        {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
        {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
        {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
        {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'A', {0x04, 0x0A, 0x11, 0x11, 0x1F, 0x11, 0x11}},
        {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
        {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
        {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
        {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
        {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
        {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'J', {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C}},
        {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
        {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
        {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
        {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
        {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
        {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
        {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
        {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
        {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
        {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
        {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
        {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
        {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    };
  for (const GlyphRow& entry : kTable) {
        if (entry.ch == ch) {
            if (row >= 0 && row < kGlyphRows) return entry.rows[row];
            return 0;
        }
    }
    return 0;
}

void appendPixel(
    MeshData& mesh,
    const Vec3& center,
    const Vec3& right,
    const Vec3& up,
    float halfSize,
    const Color4& color) {
    const Vec3 c0 = center - right * halfSize - up * halfSize;
    const Vec3 c1 = center + right * halfSize - up * halfSize;
    const Vec3 c2 = center + right * halfSize + up * halfSize;
    const Vec3 c3 = center - right * halfSize + up * halfSize;
    const Vec3 normal = cross(right, up).normalized();
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({c0, normal, color, {0.0f, 0.0f}, 7});
    mesh.vertices.push_back({c1, normal, color, {1.0f, 0.0f}, 7});
    mesh.vertices.push_back({c2, normal, color, {1.0f, 1.0f}, 7});
    mesh.vertices.push_back({c3, normal, color, {0.0f, 1.0f}, 7});
    mesh.indices.push_back(base + 0);
    mesh.indices.push_back(base + 1);
    mesh.indices.push_back(base + 2);
    mesh.indices.push_back(base + 0);
    mesh.indices.push_back(base + 2);
    mesh.indices.push_back(base + 3);
}

void appendGlyph(
    MeshData& mesh,
    char ch,
    const Vec3& origin,
    const Vec3& right,
    const Vec3& up,
    float scale,
    const Color4& color) {
    char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    const float pixel = scale * 0.22f;
    const float colStep = scale * 1.05f;
    const float rowStep = scale * 1.05f;
    for (int row = 0; row < kGlyphRows; ++row) {
        const uint8_t bits = glyphRowBits(upper, row);
        for (int col = 0; col < kGlyphCols; ++col) {
            if ((bits & (1u << (kGlyphCols - 1 - col))) == 0) continue;
            const Vec3 pixelCenter =
                origin + right * (static_cast<float>(col) * colStep) +
                up * (-static_cast<float>(row) * rowStep);
            appendPixel(mesh, pixelCenter, right, up, pixel * 0.48f, color);
        }
    }
}

} // namespace

float HudBitmapFont::lineHeight(float glyphScale) {
    return glyphScale * 1.05f * static_cast<float>(kGlyphRows + 1);
}

void HudBitmapFont::appendText(
    MeshData& mesh,
    const char* text,
    const Vec3& origin,
    const Vec3& right,
    const Vec3& up,
    float glyphScale,
    const Color4& color,
    float charSpacing) {
    if (text == nullptr) return;
    const float advance = glyphScale * 6.2f * charSpacing;
    Vec3 cursor = origin;
    for (size_t i = 0; text[i] != '\0'; ++i) {
        if (text[i] == '\n') {
            cursor = origin + up * (-lineHeight(glyphScale));
            continue;
        }
        appendGlyph(mesh, text[i], cursor, right, up, glyphScale, color);
        cursor += right * advance;
    }
}

void HudBitmapFont::appendTextLine(
    MeshData& mesh,
    const char* text,
    const Vec3& lineOrigin,
    const Vec3& right,
    const Vec3& up,
    float glyphScale,
    const Color4& color) {
    appendText(mesh, text, lineOrigin, right, up, glyphScale, color);
}

} // namespace misfits