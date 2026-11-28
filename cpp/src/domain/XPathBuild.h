#pragma once
// Construct XPath 1.0 expressions from the builder's selections (port of domain/xpath_build.py).

#include "domain/Models.h"

#include <QString>

namespace xmluvation {

/// `value` as a valid XPath 1.0 string literal (concat() when it has both quote kinds).
QString xpathLiteral(const QString &value);

/// Build an XPath expression; returns "" when no tag is selected.
///
/// * tag only                      -> `//tag/text()`
/// * tag + attribute               -> `//tag[@attr]/@attr`
/// * tag + value and/or attr value -> `//tag[predicates]` (selects the element)
QString buildXPath(const BuildCriteria &criteria);

} // namespace xmluvation
