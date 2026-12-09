#include "Arabic.h"
#include "imgui.h"

#include <algorithm>
#include <cstdio>

namespace Arabic
{
    static bool g_font = false;

    bool fontReady() { return g_font; }

    bool addFont(float size)
    {
        static const ImWchar ranges[] = {0x0600, 0x06FF, 0x0750, 0x077F, 0xFB50, 0xFDFF, 0xFE70, 0xFEFF, 0};
        static const char *files[] = {"C:\\Windows\\Fonts\\tahoma.ttf", "C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf"};
        for (auto f : files)
        {
            FILE *t = fopen(f, "rb");
            if (!t)
                continue;
            fclose(t);
            ImFontConfig cfg;
            cfg.MergeMode = true;
            cfg.PixelSnapH = true;
            if (ImGui::GetIO().Fonts->AddFontFromFileTTF(f, size, &cfg, ranges))
            {
                g_font = true;
                return true;
            }
        }
        return false;
    }

    // ---------------------------------------------------------------- UTF-8 --
    static std::u32string decode(const std::string &s)
    {
        std::u32string out;
        for (size_t i = 0; i < s.size();)
        {
            unsigned char c = (unsigned char)s[i];
            char32_t cp;
            int n;
            if (c < 0x80)
                cp = c, n = 1;
            else if ((c >> 5) == 6)
                cp = c & 0x1F, n = 2;
            else if ((c >> 4) == 14)
                cp = c & 0x0F, n = 3;
            else if ((c >> 3) == 30)
                cp = c & 0x07, n = 4;
            else
            {
                i++;
                continue;
            }
            if (i + n > s.size())
                break;
            for (int k = 1; k < n; k++)
                cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
            out.push_back(cp);
            i += n;
        }
        return out;
    }
    static std::string encode(const std::u32string &s)
    {
        std::string out;
        for (char32_t cp : s)
        {
            if (cp < 0x80)
                out.push_back((char)cp);
            else if (cp < 0x800)
                out.push_back((char)(0xC0 | (cp >> 6))), out.push_back((char)(0x80 | (cp & 0x3F)));
            else if (cp < 0x10000)
                out.push_back((char)(0xE0 | (cp >> 12))), out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))),
                    out.push_back((char)(0x80 | (cp & 0x3F)));
            else
                out.push_back((char)(0xF0 | (cp >> 18))), out.push_back((char)(0x80 | ((cp >> 12) & 0x3F))),
                    out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))), out.push_back((char)(0x80 | (cp & 0x3F)));
        }
        return out;
    }

    // ---------------------------------------------------------------- forms --
    struct Forms
    {
        char32_t c, iso, fin, ini, med; // ini == 0: joins only to the letter before it
    };
    static const Forms kForms[] = {
        {0x0621, 0xFE80, 0, 0, 0},           {0x0622, 0xFE81, 0xFE82, 0, 0},      {0x0623, 0xFE83, 0xFE84, 0, 0},
        {0x0624, 0xFE85, 0xFE86, 0, 0},      {0x0625, 0xFE87, 0xFE88, 0, 0},      {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C},
        {0x0627, 0xFE8D, 0xFE8E, 0, 0},      {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, {0x0629, 0xFE93, 0xFE94, 0, 0},
        {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0},
        {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, {0x062F, 0xFEA9, 0xFEAA, 0, 0},
        {0x0630, 0xFEAB, 0xFEAC, 0, 0},      {0x0631, 0xFEAD, 0xFEAE, 0, 0},      {0x0632, 0xFEAF, 0xFEB0, 0, 0},
        {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC},
        {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8},
        {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC}, {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, {0x0640, 0x0640, 0x0640, 0x0640, 0x0640},
        {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4}, {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8}, {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC},
        {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8},
        {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, {0x0648, 0xFEED, 0xFEEE, 0, 0},      {0x0649, 0xFEEF, 0xFEF0, 0, 0},
        {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}, {0x067E, 0xFB56, 0xFB57, 0xFB58, 0xFB59}, {0x0686, 0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D},
        {0x0698, 0xFB8A, 0xFB8B, 0, 0},      {0x06A9, 0xFB8E, 0xFB8F, 0xFB90, 0xFB91}, {0x06AF, 0xFB92, 0xFB93, 0xFB94, 0xFB95},
        {0x06CC, 0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF}};

    static const Forms *formsOf(char32_t c)
    {
        for (auto &f : kForms)
            if (f.c == c)
                return &f;
        return nullptr;
    }
    static bool isMark(char32_t c) { return (c >= 0x064B && c <= 0x065F) || c == 0x0670; }
    static bool isArabic(char32_t c) { return (c >= 0x0600 && c <= 0x06FF) || (c >= 0x0750 && c <= 0x077F) || (c >= 0xFB50 && c <= 0xFEFF); }

    bool hasArabic(const std::string &utf8)
    {
        for (char32_t c : decode(utf8))
            if (isArabic(c))
                return true;
        return false;
    }

    std::string shape(const std::string &utf8)
    {
        std::u32string in = decode(utf8);
        bool any = false;
        for (char32_t c : in)
            any |= isArabic(c);
        if (!any)
            return utf8;
        // 1) joined forms (marks are skipped when looking at the neighbours)
        std::u32string joined;
        for (size_t i = 0; i < in.size(); i++)
        {
            char32_t c = in[i];
            const Forms *f = formsOf(c);
            if (!f)
            {
                joined.push_back(c);
                continue;
            }
            auto neighbour = [&](int dir) -> const Forms *
            {
                for (long j = (long)i + dir; j >= 0 && j < (long)in.size(); j += dir)
                {
                    if (isMark(in[j]))
                        continue;
                    return formsOf(in[j]);
                }
                return nullptr;
            };
            const Forms *prev = neighbour(-1), *next = neighbour(+1);
            bool joinPrev = prev && prev->ini;   // the letter before joins forward
            bool joinNext = f->ini && next;      // this one joins forward and there is a letter after
            // lam + alef = one ligature
            if (c == 0x0644 && next)
            {
                size_t j = i + 1;
                while (j < in.size() && isMark(in[j]))
                    j++;
                char32_t a = j < in.size() ? in[j] : 0;
                char32_t lig = 0;
                if (a == 0x0622)
                    lig = 0xFEF5;
                else if (a == 0x0623)
                    lig = 0xFEF7;
                else if (a == 0x0625)
                    lig = 0xFEF9;
                else if (a == 0x0627)
                    lig = 0xFEFB;
                if (lig)
                {
                    joined.push_back(joinPrev ? lig + 1 : lig);
                    i = j;
                    continue;
                }
            }
            char32_t out = joinPrev && joinNext ? f->med : joinPrev ? f->fin : joinNext ? f->ini : f->iso;
            joined.push_back(out ? out : c);
        }
        // 2) visual order: the line is right-to-left; latin words / numbers stay left-to-right inside
        struct Run
        {
            std::u32string text;
            bool rtl;
        };
        std::vector<Run> runs;
        auto strong = [](char32_t c) { return isArabic(c) ? 1 : ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c > 0x7F) ? 0 : -1; };
        for (size_t i = 0; i < joined.size(); i++)
        {
            char32_t c = joined[i];
            int k = strong(c);
            bool rtl = k == 1;
            if (k == -1)
            {
                // a space / sign between two latin words stays latin, else it belongs to the Arabic
                int nextStrong = 1;
                for (size_t j = i + 1; j < joined.size(); j++)
                    if (strong(joined[j]) != -1)
                    {
                        nextStrong = strong(joined[j]);
                        break;
                    }
                bool prevLtr = !runs.empty() && !runs.back().rtl;
                rtl = !(prevLtr && nextStrong == 0);
            }
            if (runs.empty() || runs.back().rtl != rtl)
                runs.push_back({U"", rtl});
            runs.back().text.push_back(c);
        }
        std::u32string visual;
        for (auto it = runs.rbegin(); it != runs.rend(); ++it)
        {
            if (it->rtl)
            {
                std::u32string r(it->text.rbegin(), it->text.rend());
                // mirror brackets in RTL runs
                for (auto &c : r)
                    c = c == '(' ? ')' : c == ')' ? '(' : c == '[' ? ']' : c == ']' ? '[' : c;
                visual += r;
            }
            else
                visual += it->text;
        }
        return encode(visual);
    }
} // namespace Arabic
