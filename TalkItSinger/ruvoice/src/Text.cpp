#include "Text.h"

#include <algorithm>

namespace ruvoice
{
// --- Unicode ------------------------------------------------------------

u16 fromUtf8 (std::string_view s)
{
    u16 out;
    out.reserve (s.size());
    for (size_t i = 0; i < s.size();)
    {
        const auto b = (unsigned char) s[i];
        char32_t cp = 0xFFFD;
        size_t n = 1;
        if (b < 0x80) cp = b;
        else if ((b >> 5) == 0x6 && i + 1 < s.size()) { cp = ((b & 0x1Fu) << 6) | ((unsigned char) s[i + 1] & 0x3Fu); n = 2; }
        else if ((b >> 4) == 0xE && i + 2 < s.size())
        {
            cp = ((b & 0x0Fu) << 12) | (((unsigned char) s[i + 1] & 0x3Fu) << 6) | ((unsigned char) s[i + 2] & 0x3Fu);
            n = 3;
        }
        else if ((b >> 3) == 0x1E && i + 3 < s.size())
        {
            cp = ((b & 0x07u) << 18) | (((unsigned char) s[i + 1] & 0x3Fu) << 12) | (((unsigned char) s[i + 2] & 0x3Fu) << 6)
               | ((unsigned char) s[i + 3] & 0x3Fu);
            n = 4;
        }
        i += n;
        if (cp >= 0x10000)
        {
            cp -= 0x10000;
            out += (char16_t) (0xD800 + (cp >> 10));
            out += (char16_t) (0xDC00 + (cp & 0x3FF));
        }
        else
        {
            out += (char16_t) cp;
        }
    }
    return out;
}

std::string toUtf8 (u16v s)
{
    std::string out;
    out.reserve (s.size() * 2);
    for (size_t i = 0; i < s.size(); ++i)
    {
        char32_t cp = s[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (cp < 0x80) out += (char) cp;
        else if (cp < 0x800) { out += (char) (0xC0 | (cp >> 6)); out += (char) (0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000)
        {
            out += (char) (0xE0 | (cp >> 12)); out += (char) (0x80 | ((cp >> 6) & 0x3F)); out += (char) (0x80 | (cp & 0x3F));
        }
        else
        {
            out += (char) (0xF0 | (cp >> 18)); out += (char) (0x80 | ((cp >> 12) & 0x3F));
            out += (char) (0x80 | ((cp >> 6) & 0x3F)); out += (char) (0x80 | (cp & 0x3F));
        }
    }
    return out;
}

bool isWhiteSpace (char16_t c)
{
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A)
        || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

bool isLetterOrDigit (char16_t c)
{
    if (c < 0x80)
        return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    if (c >= 0xC0 && c <= 0x2C1) return c != 0xD7 && c != 0xF7;
    if (c >= 0x370 && c <= 0x3FF) return c != 0x375 && c != 0x37E && c != 0x384 && c != 0x385 && c != 0x387 && c != 0x3F6;
    if (c >= 0x400 && c <= 0x52F) return ! (c >= 0x482 && c <= 0x489);
    if (c >= 0x660 && c <= 0x669) return true;    // Arabic-Indic digits
    if (c >= 0x4E00 && c <= 0x9FFF) return true;  // CJK
    return false;
}

u16 trim (u16v s)
{
    size_t a = 0, b = s.size();
    while (a < b && isWhiteSpace (s[a])) ++a;
    while (b > a && isWhiteSpace (s[b - 1])) --b;
    return u16 (s.substr (a, b - a));
}

bool endsWith (u16v s, u16v suffix)
{
    return s.size() >= suffix.size() && s.substr (s.size() - suffix.size()) == suffix;
}

bool startsWith (u16v s, u16v prefix)
{
    return s.size() >= prefix.size() && s.substr (0, prefix.size()) == prefix;
}

bool contains (u16v s, char16_t c)
{
    return s.find (c) != u16v::npos;
}

// --- RussianLetters -----------------------------------------------------

bool isVowel (char16_t c)
{
    return contains (u"аеёиоуыэюя", c);
}

char16_t toLower (char16_t c)
{
    if (c >= u'А' && c <= u'Я') return (char16_t) (c + 0x20);
    if (c == u'Ё') return u'ё';
    if (c >= 0x400 && c <= 0x40F) return (char16_t) (c + 0x50);
    if (c >= u'A' && c <= u'Z') return (char16_t) (c + 0x20);
    return c;
}

u16 lower (u16v s)
{
    u16 out (s);
    for (auto& c : out)
        c = toLower (c);
    return out;
}

int countVowels (u16v word)
{
    return (int) std::count_if (word.begin(), word.end(), isVowel);
}

u16 key (u16v word)
{
    u16 out;
    out.reserve (word.size());
    for (const auto c : word)
        if (c != stressMark)
            out += c == u'ё' ? u'е' : c;
    return out;
}

Marked parseMarked (u16v marked)
{
    Marked result;
    result.letters.reserve (marked.size());
    for (size_t i = 0; i < marked.size(); ++i)
    {
        if (marked[i] == stressMark)
        {
            if (i + 1 < marked.size() && isVowel (marked[i + 1]) && result.stress < 0)
                result.stress = (int) result.letters.size();
            continue;
        }
        result.letters += marked[i];
    }
    return result;
}

u16 mark (u16v letters, int stress)
{
    if (stress < 0)
        return u16 (letters);
    u16 out (letters.substr (0, (size_t) stress));
    out += stressMark;
    out += letters.substr ((size_t) stress);
    return out;
}

// --- Tokenizer ----------------------------------------------------------

namespace
{
bool isWordStart (u16v text, size_t i)
{
    return isCyrillic (text[i])
        || (text[i] == stressMark && i + 1 < text.size() && isVowel (toLower (text[i + 1])));
}

void appendLetter (u16& part, char16_t c)
{
    // Precomposed е and и with a grave accent are stress marks too.
    if (c == u'ѐ' || c == u'Ѐ') { part += stressMark; part += u'е'; }
    else if (c == u'ѝ' || c == u'Ѝ') { part += stressMark; part += u'и'; }
    else part += toLower (c);
}

/** Folds a combining mark into the letter before it. */
void applyCombining (u16& part, char16_t mark)
{
    if (part.empty())
        return;
    const auto last = part.size() - 1;
    if ((mark == 0x301 || mark == 0x300) && isVowel (part[last]))
    {
        if (last == 0 || part[last - 1] != stressMark)
            part.insert (last, 1, stressMark);
    }
    else if (mark == 0x308 && part[last] == u'е')
        part[last] = u'ё';
    else if (mark == 0x306 && part[last] == u'и')
        part[last] = u'й';
}

/** Reads one word, splitting it at inner hyphens into parts. */
size_t readWord (u16v text, size_t i, std::vector<Token>& tokens)
{
    u16 part;
    auto partStart = i;
    bool afterHyphen = false;
    const auto flush = [&] {
        if (! part.empty())
            tokens.push_back ({ TokenKind::Word, part, (int) partStart, (int) (i - partStart), afterHyphen });
        part.clear();
    };
    while (i < text.size())
    {
        const auto c = text[i];
        if (isCyrillic (c))
        {
            appendLetter (part, c);
            ++i;
        }
        else if (c == stressMark && isWordStart (text, i))
        {
            part += stressMark;
            ++i;
        }
        else if (isCombiningMark (c))
        {
            applyCombining (part, c);
            ++i;
        }
        else if ((c == u'-' || c == u'‐' || c == u'‑') && i + 1 < text.size() && isWordStart (text, i + 1) && ! part.empty())
        {
            flush();
            afterHyphen = true;
            ++i;
            partStart = i;
        }
        else
            break;
    }
    flush();
    return i;
}

bool isRunMark (char16_t c)
{
    return c == u'.' || c == u'!' || c == u'?' || c == u'…';
}
} // namespace

std::vector<Token> tokenize (u16v text)
{
    std::vector<Token> tokens;
    size_t i = 0;
    while (i < text.size())
    {
        const auto c = text[i];
        if (isWordStart (text, i))
        {
            i = readWord (text, i, tokens);
        }
        else if (isLatin (c))
        {
            const auto start = i;
            while (i < text.size() && (isLatin (text[i]) || (text[i] == u'\'' && i + 1 < text.size() && isLatin (text[i + 1]))))
                ++i;
            tokens.push_back ({ TokenKind::Latin, u16 (text.substr (start, i - start)), (int) start, (int) (i - start) });
        }
        else if (isAsciiDigit (c))
        {
            const auto start = i;
            while (i < text.size() && isAsciiDigit (text[i]))
                ++i;
            tokens.push_back ({ TokenKind::Number, u16 (text.substr (start, i - start)), (int) start, (int) (i - start) });
        }
        else
        {
            const char16_t* boundary = nullptr;
            if (c == u'.' || c == u'…') boundary = u".";
            else if (c == u'!') boundary = u"!";
            else if (c == u'?') boundary = u"?";
            else if (c == u',' || c == u';' || c == u':' || c == u'—' || c == u'–' || c == u'(' || c == u')') boundary = u",";
            // A hyphen standing alone between spaces is a dash.
            else if (c == u'-' && (i == 0 || isWhiteSpace (text[i - 1]))) boundary = u",";

            const char16_t* symbol = nullptr;
            switch (c)
            {
                case u'%': symbol = u"процентов"; break;
                case u'№': symbol = u"номер"; break;
                case u'&': symbol = u"и"; break;
                case u'$': symbol = u"долларов"; break;
                case u'€': symbol = u"евро"; break;
                case u'₽': symbol = u"рублей"; break;
                default: break;
            }
            if (boundary != nullptr)
            {
                // Collapse runs like "?!" or "..." into the first boundary.
                const auto start = i;
                while (i + 1 < text.size() && isRunMark (text[i + 1]))
                    ++i;
                u16 kind = boundary;
                if (kind == u"!" && text.substr (start, i + 1 - start).find (u'?') != u16v::npos)
                    kind = u"?";
                tokens.push_back ({ TokenKind::Boundary, kind, (int) start, (int) (i + 1 - start) });
            }
            else if (symbol != nullptr)
            {
                tokens.push_back ({ TokenKind::Symbol, symbol, (int) i, 1 });
            }
            ++i;
        }
    }
    return tokens;
}
} // namespace ruvoice
