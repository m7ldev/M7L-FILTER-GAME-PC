#pragma once
// Arabic in the ImGui menu:
//   * the glyphs come from a Windows font with Arabic letters (Tahoma / Segoe UI / Arial),
//     merged into the menu font at start (Arabic::addFont)
//   * ImGui draws left-to-right, letter by letter: Arabic::shape() turns the text into the joined
//     forms (initial / medial / final / isolated, lam-alef) and puts it in visual (right-to-left) order.
#include <string>
#include <vector>
#include <cstdint>

namespace Arabic
{
    bool addFont(float size); // merge an Arabic system font into the last added font
    bool fontReady();
    bool hasArabic(const std::string &utf8);
    std::string shape(const std::string &utf8); // logical UTF-8 -> joined, visual order UTF-8
} // namespace Arabic
