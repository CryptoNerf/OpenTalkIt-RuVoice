#pragma once

// Text helpers (port of TiSpeech.Russian/Text: RussianLetters, Tokenizer) and
// the few Unicode facts .NET's char gives the C# code. Text is UTF-16, as in
// C#, so token positions match the C# front end's exactly.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ruvoice
{
using u16 = std::u16string;
using u16v = std::u16string_view;

// --- Unicode ------------------------------------------------------------

u16 fromUtf8 (std::string_view utf8);
std::string toUtf8 (u16v text);

/** char.IsWhiteSpace. */
bool isWhiteSpace (char16_t c);
/** char.IsLetterOrDigit, for the scripts a Russian text may hold. */
bool isLetterOrDigit (char16_t c);
inline bool isAsciiDigit (char16_t c) { return c >= u'0' && c <= u'9'; }

/** string.Trim(): leading and trailing white space. */
u16 trim (u16v s);
bool endsWith (u16v s, u16v suffix);
bool startsWith (u16v s, u16v prefix);
bool contains (u16v s, char16_t c);

// --- RussianLetters -----------------------------------------------------

constexpr char16_t stressMark = u'+';

inline bool isCyrillic (char16_t c) { return c >= 0x400 && c <= 0x4FF; }
bool isVowel (char16_t c);
inline bool isLatin (char16_t c) { return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z'); }
inline bool isCombiningMark (char16_t c) { return c >= 0x300 && c <= 0x36F; }
char16_t toLower (char16_t c);
u16 lower (u16v s);
int countVowels (u16v word);
/** Dictionary key: lower case, ё folded to е, no stress marks. */
u16 key (u16v word);

struct Marked
{
    u16 letters;
    int stress = -1;
};
/** "мол+око" → letters and the stressed letter's index (-1 when unmarked). */
Marked parseMarked (u16v marked);
/** "молоко", 5 → "молок+о". */
u16 mark (u16v letters, int stress);

// --- Tokenizer ----------------------------------------------------------

enum class TokenKind { Word, Latin, Number, Boundary, Symbol };

struct Token
{
    TokenKind kind;
    u16 text;
    int start = 0;
    int length = 0;
    bool afterHyphen = false;
};

std::vector<Token> tokenize (u16v text);
} // namespace ruvoice
