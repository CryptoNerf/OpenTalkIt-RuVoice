#pragma once

// UTF-8 to and from code points, for the singer library's own use.

#include <string>
#include <string_view>

namespace singer::utf8
{
/** Decodes UTF-8; false (and `out` partly filled) on a malformed sequence. */
inline bool decode (std::string_view s, std::u32string& out)
{
    for (size_t i = 0; i < s.size();)
    {
        const auto b = (unsigned char) s[i];
        const int extra = b < 0x80 ? 0 : (b >> 5) == 6 ? 1 : (b >> 4) == 14 ? 2 : (b >> 3) == 30 ? 3 : -1;
        if (extra < 0 || (extra > 0 && i + (size_t) extra >= s.size()))
            return false;
        char32_t c = extra == 0 ? b : extra == 1 ? (b & 0x1Fu) : extra == 2 ? (b & 0x0Fu) : (b & 0x07u);
        for (int k = 1; k <= extra; ++k)
        {
            const auto next = (unsigned char) s[i + (size_t) k];
            if ((next & 0xC0) != 0x80)
                return false;
            c = (c << 6) | (next & 0x3Fu);
        }
        out.push_back (c);
        i += (size_t) extra + 1;
    }
    return true;
}

inline std::string encode (std::u32string_view s)
{
    std::string out;
    for (const char32_t c : s)
    {
        if (c < 0x80)
            out += (char) c;
        else if (c < 0x800)
        {
            out += (char) (0xC0 | (c >> 6));
            out += (char) (0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            out += (char) (0xE0 | (c >> 12));
            out += (char) (0x80 | ((c >> 6) & 0x3F));
            out += (char) (0x80 | (c & 0x3F));
        }
        else
        {
            out += (char) (0xF0 | (c >> 18));
            out += (char) (0x80 | ((c >> 12) & 0x3F));
            out += (char) (0x80 | ((c >> 6) & 0x3F));
            out += (char) (0x80 | (c & 0x3F));
        }
    }
    return out;
}
} // namespace singer::utf8
