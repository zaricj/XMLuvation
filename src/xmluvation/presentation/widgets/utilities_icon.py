"""Outline "four tiles" icon for the Utilities page, drawn in code.

Like :mod:`.code_icon`: no Windows theme icon fits, so this engine draws one in the
palette's ``Text`` color to match the other sidebar icons.
"""

from __future__ import annotations

from PySide6.QtCore import QRect, QRectF, QSize, Qt
from PySide6.QtGui import (
    QColor,
    QGuiApplication,
    QIcon,
    QIconEngine,
    QPainter,
    QPalette,
    QPen,
    QPixmap,
)

_GRID = 16.0  # drawing is designed on a 16 x 16 grid and scaled to the requested size
_TILES = ((2, 2), (9, 2), (2, 9), (9, 9))  # top-left corners of the 5 x 5 tiles


class UtilitiesIconEngine(QIconEngine):
    def paint(self, painter: QPainter, rect: QRect, mode: QIcon.Mode, state: QIcon.State) -> None:
        group = (
            QPalette.ColorGroup.Disabled
            if mode == QIcon.Mode.Disabled
            else QPalette.ColorGroup.Active
        )
        color: QColor = QGuiApplication.palette().color(group, QPalette.ColorRole.Text)
        side = min(rect.width(), rect.height())
        scale = side / _GRID
        x0 = rect.x() + (rect.width() - side) / 2
        y0 = rect.y() + (rect.height() - side) / 2

        painter.save()
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(color, max(1.0, scale))
        pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        painter.setPen(pen)
        painter.setBrush(Qt.BrushStyle.NoBrush)
        for x, y in _TILES:
            tile = QRectF(x0 + x * scale, y0 + y * scale, 5 * scale, 5 * scale)
            painter.drawRoundedRect(tile, 1.2 * scale, 1.2 * scale)
        painter.restore()

    def pixmap(self, size: QSize, mode: QIcon.Mode, state: QIcon.State) -> QPixmap:
        pixmap = QPixmap(size)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        self.paint(painter, QRect(0, 0, size.width(), size.height()), mode, state)
        painter.end()
        return pixmap

    def clone(self) -> QIconEngine:
        return UtilitiesIconEngine()


def utilities_icon() -> QIcon:
    return QIcon(UtilitiesIconEngine())
