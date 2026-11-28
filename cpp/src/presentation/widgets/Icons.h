#pragma once
// Sidebar icons (ports of widgets/steady_icon.py, code_icon.py and table_icon.py).

#include <QIcon>

namespace xmluvation::icons {

/// `source`, but Selected/Active modes paint like Normal (Windows theme icons otherwise
/// turn black on the sidebar's selected item).
QIcon steady(const QIcon &source);

/// Outline "</>" markup icon in the palette's Text color.
QIcon code();

/// Outline table icon in the palette's Text color.
QIcon table();

} // namespace xmluvation::icons
