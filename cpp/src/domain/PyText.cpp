#include "domain/PyText.h"

#include <QStringView>

#include <array>
#include <charconv>
#include <cmath>
#include <system_error>

namespace xmluvation::py {

bool isSpace(char32_t c) noexcept
{
    // Python: characters with bidirectional type WS, B or S, or category Zs.
    switch (c) {
    case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
    case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20:
    case 0x85: case 0xA0: case 0x1680:
    case 0x2028: case 0x2029: case 0x202F: case 0x205F: case 0x3000:
        return true;
    default:
        return c >= 0x2000 && c <= 0x200A;
    }
}

QString strip(const QString &text)
{
    const QList<uint> ucs = text.toUcs4();
    qsizetype begin = 0;
    qsizetype end = ucs.size();
    while (begin < end && isSpace(ucs[begin]))
        ++begin;
    while (end > begin && isSpace(ucs[end - 1]))
        --end;
    if (begin == 0 && end == ucs.size())
        return text;
    return QString::fromUcs4(reinterpret_cast<const char32_t *>(ucs.constData()) + begin, end - begin);
}

QStringList split(const QString &text, QChar sep)
{
    return text.split(sep, Qt::KeepEmptyParts);
}

namespace {

struct FullFold {
    char32_t from;
    const char16_t *to;
};

// Unicode CaseFolding.txt status "F" entries that commonly occur in Western text.
// Everything else is covered by QString::toCaseFolded (status "C"/"S").
constexpr std::array<FullFold, 20> kFullFolds{{
    {0x00DF, u"ss"},   {0x1E9E, u"ss"},   {0x0130, u"i̇"}, {0x0149, u"ʼn"},
    {0x01F0, u"ǰ"}, {0x0390, u"ΐ"}, {0x03B0, u"ΰ"},
    {0x0587, u"եւ"}, {0x1E96, u"ẖ"}, {0x1E97, u"ẗ"},
    {0x1E98, u"ẘ"}, {0x1E99, u"ẙ"}, {0x1E9A, u"aʾ"},
    {0xFB00, u"ff"},   {0xFB01, u"fi"},   {0xFB02, u"fl"},   {0xFB03, u"ffi"},
    {0xFB04, u"ffl"},  {0xFB05, u"st"},   {0xFB06, u"st"},
}};

} // namespace

QString casefold(const QString &text)
{
    bool needsFull = false;
    for (QChar ch : text) {
        const char16_t u = ch.unicode();
        if (u == 0x00DF || u == 0x1E9E || u == 0x0130 || u == 0x0149 || u == 0x01F0
            || u == 0x0390 || u == 0x03B0 || u == 0x0587 || (u >= 0x1E96 && u <= 0x1E9A)
            || (u >= 0xFB00 && u <= 0xFB06)) {
            needsFull = true;
            break;
        }
    }
    if (!needsFull)
        return text.toCaseFolded();

    QString out;
    out.reserve(text.size() + 8);
    for (QChar ch : text) {
        const char16_t u = ch.unicode();
        bool replaced = false;
        for (const auto &fold : kFullFolds) {
            if (fold.from == u) {
                out += QString::fromUtf16(fold.to);
                replaced = true;
                break;
            }
        }
        if (!replaced)
            out += ch;
    }
    return out.toCaseFolded();
}

int compareCodePoints(const QString &a, const QString &b) noexcept
{
    // UTF-16 code unit order equals code point order except that surrogates (U+D800..DFFF,
    // used for code points >= U+10000) sort before U+E000..U+FFFF. Fix up that one case.
    const qsizetype n = std::min(a.size(), b.size());
    for (qsizetype i = 0; i < n; ++i) {
        char16_t x = a[i].unicode();
        char16_t y = b[i].unicode();
        if (x == y)
            continue;
        auto key = [](char16_t c) -> uint32_t {
            if (c >= 0xD800 && c <= 0xDFFF)
                return c + 0x2000u; // above every BMP code unit
            if (c >= 0xE000)
                return c - 0x800u;
            return c;
        };
        return key(x) < key(y) ? -1 : 1;
    }
    if (a.size() == b.size())
        return 0;
    return a.size() < b.size() ? -1 : 1;
}

QString pathSuffix(const QString &fileName)
{
    // pathlib: the suffix starts at the last dot, unless the name is only that dot
    // (leading dot of a hidden file) or ends with a dot.
    const qsizetype dot = fileName.lastIndexOf(u'.');
    if (dot <= 0 || dot == fileName.size() - 1)
        return {};
    return fileName.mid(dot);
}

QString pathStem(const QString &fileName)
{
    const QString suffix = pathSuffix(fileName);
    return suffix.isEmpty() ? fileName : fileName.left(fileName.size() - suffix.size());
}

QString floatRepr(double value)
{
    if (std::isnan(value))
        return QStringLiteral("nan");
    if (std::isinf(value))
        return value > 0 ? QStringLiteral("inf") : QStringLiteral("-inf");
    std::array<char, 64> buf{};
    // Python repr: shortest round-trip digits; scientific when exponent < -4 or >= 16.
    const double magnitude = std::fabs(value);
    std::to_chars_result res{};
    const bool scientific = magnitude != 0.0 && (magnitude < 1e-4 || magnitude >= 1e16);
    if (scientific)
        res = std::to_chars(buf.data(), buf.data() + buf.size(), value, std::chars_format::scientific);
    else
        res = std::to_chars(buf.data(), buf.data() + buf.size(), value, std::chars_format::fixed);
    QString text = QString::fromLatin1(buf.data(), res.ptr - buf.data());
    if (scientific) {
        // C++ gives "1e+16" / "1.5e-05"; Python gives "1e+16" / "1.5e-05" as well, but
        // needs at least two exponent digits, which to_chars already provides.
        return text;
    }
    if (!text.contains(u'.'))
        text += QStringLiteral(".0");
    return text;
}

} // namespace xmluvation::py
