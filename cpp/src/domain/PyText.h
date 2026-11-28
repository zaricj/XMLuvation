#pragma once
// Text helpers that reproduce Python's str semantics where the CSV output depends on them.

#include <QString>
#include <QStringList>

namespace xmluvation::py {

/// `str.isspace()` for one code point (wider than QChar::isSpace: includes U+001C..U+001F).
bool isSpace(char32_t c) noexcept;

/// `str.strip()` with Python's whitespace set.
QString strip(const QString &text);

/// `str.split(sep)` (never drops empty parts).
QStringList split(const QString &text, QChar sep);

/// `str.casefold()`: full Unicode case folding (QString::toCaseFolded only does simple
/// folding, e.g. it keeps "ß"; casefold turns it into "ss").
QString casefold(const QString &text);

/// Python's `<` on str: compares code points (QString compares UTF-16 code units).
int compareCodePoints(const QString &a, const QString &b) noexcept;

/// `Path(name).stem` and `Path(name).suffix` for a bare file name.
QString pathStem(const QString &fileName);
QString pathSuffix(const QString &fileName);

/// `repr(float)` (shortest round-trip, "3.0" for integral values, "inf", "nan").
QString floatRepr(double value);

} // namespace xmluvation::py
