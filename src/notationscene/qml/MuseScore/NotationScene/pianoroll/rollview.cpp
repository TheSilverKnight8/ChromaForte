/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Chromaforte
 * A piano sheet music editor, based on MuseScore Studio
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "rollview.h"

#include <cmath>

#include <QPainter>
#include <QWheelEvent>

#include "engraving/dom/measure.h"

#include "translation.h"

using namespace mu::notation;
using namespace mu::engraving;
using namespace muse;
using namespace muse::ui;

static constexpr double MAX_ROW_HEIGHT = 16.0;
static constexpr double MIN_SCALE = 8.0 / Constants::DIVISION; // pixels in a tick
static constexpr double MAX_SCALE = 800.0 / Constants::DIVISION;

static bool isBlackKey(int pitch)
{
    static constexpr bool IS_BLACK[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    return IS_BLACK[((pitch % 12) + 12) % 12];
}

RollView::RollView(double minRowHeight, QQuickItem* parent)
    : muse::uicomponents::QuickPaintedView(parent), muse::Contextable(muse::iocCtxForQmlObject(this)), m_minRowHeight(minRowHeight)
{
}

void RollView::updateOnUiChanges(async::Asyncable* receiver)
{
    uiConfiguration()->currentThemeChanged().onNotify(receiver, [this]() {
        update();
    });
    uiConfiguration()->fontChanged().onNotify(receiver, [this]() {
        update();
    });
}

void RollView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QuickPaintedView::geometryChange(newGeometry, oldGeometry);
    setLeft(m_left);
    setTop(m_top);
}

//---------------------------------------------------------
//   Places
//---------------------------------------------------------

double RollView::xOf(double tick) const
{
    return KEYS_WIDTH + (tick - m_left) * m_scale;
}

double RollView::tickOf(double x) const
{
    return m_left + (x - KEYS_WIDTH) / m_scale;
}

double RollView::visibleTicks() const
{
    return std::max(width() - KEYS_WIDTH - RIGHT_MARGIN, 1.0) / m_scale;
}

double RollView::rowHeight() const
{
    return std::clamp(notesArea().height() / (m_highestPitch - m_lowestPitch + 1), m_minRowHeight, MAX_ROW_HEIGHT);
}

double RollView::rowsHeight() const
{
    return (m_highestPitch - m_lowestPitch + 1) * rowHeight();
}

double RollView::yOfPitch(int pitch) const
{
    return notesArea().top() - m_top + (m_highestPitch - pitch) * rowHeight();
}

//! At least two octaves, and some room above and below
void RollView::setPitches(int lowest, int highest)
{
    const int missing = std::max(0, 24 - (highest - lowest));
    m_lowestPitch = std::max(0, lowest - 2 - missing / 2);
    m_highestPitch = std::min(127, highest + 2 + (missing + 1) / 2);
}

//---------------------------------------------------------
//   Scrolling and zoom
//---------------------------------------------------------

void RollView::setLeft(double tick)
{
    m_left = std::clamp(tick, 0.0, std::max(totalTicks() - visibleTicks(), 0.0));
    emit scrollChanged();
    update();
}

void RollView::setTop(double top)
{
    m_top = std::clamp(top, 0.0, std::max(rowsHeight() - notesArea().height(), 0.0));
    emit scrollChanged();
    update();
}

void RollView::setScale(double scale, double x)
{
    x = std::max(x, KEYS_WIDTH);
    const double tick = tickOf(x);
    m_scale = std::clamp(scale, MIN_SCALE, MAX_SCALE);
    setLeft(tick - (x - KEYS_WIDTH) / m_scale);
}

void RollView::showTick(double from, double to)
{
    const double visible = visibleTicks();
    if (from < m_left || std::min(to, from + visible) > m_left + visible) {
        setLeft(from - visible * 0.2);
    }
}

//! While the piece is playing: goes on when the position leaves the view
void RollView::turnPage(double tick)
{
    const double x = xOf(tick);
    if (x < KEYS_WIDTH || x > width() - RIGHT_MARGIN) {
        setLeft(tick - visibleTicks() * 0.05);
    }
}

qreal RollView::startHorizontalScrollPosition() const
{
    const double total = totalTicks();
    return total > 0.0 ? m_left / total : 0.0;
}

qreal RollView::horizontalScrollbarSize() const
{
    const double total = totalTicks();
    return total > 0.0 ? std::min(visibleTicks() / total, 1.0) : 1.0;
}

qreal RollView::startVerticalScrollPosition() const
{
    return m_top / rowsHeight();
}

qreal RollView::verticalScrollbarSize() const
{
    return std::min(notesArea().height() / rowsHeight(), 1.0);
}

void RollView::scrollHorizontal(qreal position)
{
    setLeft(position * totalTicks());
}

void RollView::scrollVertical(qreal position)
{
    setTop(position * rowsHeight());
}

void RollView::pinchToZoom(qreal factor, const QPointF& pos)
{
    setScale(m_scale * factor, pos.x());
}

void RollView::wheelEvent(QWheelEvent* event)
{
    QPointF delta = event->pixelDelta();
    if (delta.isNull()) {
        delta = QPointF(event->angleDelta()) * 0.5;
    }

    if (event->modifiers() & Qt::ControlModifier) {
        setScale(m_scale * std::pow(1.005, delta.x() + delta.y()), event->position().x());
        return;
    }

    // Up and down goes through the piece too when there are no more notes above and below
    const bool hasMoreNotes = verticalScrollbarSize() < 1.0;
    if ((event->modifiers() & Qt::ShiftModifier) || !hasMoreNotes) {
        delta = QPointF(delta.x() + delta.y(), 0.0);
    }
    setLeft(m_left - delta.x() / m_scale);
    setTop(m_top - delta.y());
}

//---------------------------------------------------------
//   Painting
//---------------------------------------------------------

QColor RollView::withOpacity(QColor color, double opacity)
{
    color.setAlphaF(opacity);
    return color;
}

void RollView::preparePainter(QPainter* painter) const
{
    painter->setRenderHint(QPainter::Antialiasing);
    QFont font(QString::fromStdString(uiConfiguration()->fontFamily()));
    font.setPixelSize(uiConfiguration()->fontSize(FontSizeType::BODY));
    painter->setFont(font);
}

void RollView::paintGrid(QPainter* painter, const QRectF& area) const
{
    const QColor line = uiConfiguration()->currentTheme().values[STROKE_COLOR].value<QColor>();
    for (const Bar& bar : bars()) {
        const double left = xOf(bar.tick);
        const double right = xOf(bar.tick + bar.ticks);
        if (right < KEYS_WIDTH || left > width()) {
            continue;
        }
        const Fraction timeSig = bar.measure->timesig();
        const int beat = std::max(Fraction(1, std::max(timeSig.denominator(), 1)).ticks(), 1);
        painter->setPen(QPen(withOpacity(line, 0.45), 1.0));
        if (beat * m_scale >= 12.0) {
            for (int tick = beat; tick < bar.ticks; tick += beat) {
                const double x = xOf(bar.tick + tick);
                if (x > KEYS_WIDTH) {
                    painter->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
                }
            }
        }
        painter->setPen(QPen(line, 1.5));
        for (const double x : { left, right }) {
            if (x >= KEYS_WIDTH) {
                painter->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
            }
        }
    }
}

void RollView::paintRuler(QPainter* painter, const QRectF& area) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    painter->fillRect(area, theme.values[BUTTON_COLOR].value<QColor>());
    painter->save();
    painter->setClipRect(area.adjusted(KEYS_WIDTH, 0.0, 0.0, 0.0));
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor text = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QFontMetricsF metrics(painter->font());
    double free = -1.0;
    for (const Bar& bar : bars()) {
        const double x = xOf(bar.tick);
        const double right = xOf(bar.tick + bar.ticks);
        if (right < KEYS_WIDTH || x > width()) {
            continue;
        }
        painter->setPen(QPen(line, 1.5));
        painter->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));

        if (bar.measure->irregular()) {
            continue; // a pickup measure has no number of its own, as in the sheet music
        }
        QString label = QString::number(bar.measure->no() + 1);
        if (bar.pass > 1) {
            //: A measure that is played again: its number, and how many times it has been played by then
            label = qtrc("performance", "%1 (time %2)").arg(label).arg(bar.pass);
        }
        const double at = std::max(x, KEYS_WIDTH) + 6.0;
        const double labelWidth = metrics.horizontalAdvance(label);
        if (at > free && (x >= KEYS_WIDTH || at + labelWidth < right)) {
            painter->setPen(text);
            painter->drawText(QRectF(at, area.top(), labelWidth + 4.0, area.height()), Qt::AlignVCenter | Qt::AlignLeft, label);
            free = at + labelWidth + 10.0;
        }
    }
    painter->restore();
}

//! The rows of the black keys are darker
void RollView::paintRows(QPainter* painter) const
{
    const QColor line = uiConfiguration()->currentTheme().values[STROKE_COLOR].value<QColor>();
    const double row = rowHeight();
    painter->setRenderHint(QPainter::Antialiasing, false);
    for (int pitch = m_lowestPitch; pitch <= m_highestPitch; ++pitch) {
        if (isBlackKey(pitch)) {
            painter->fillRect(QRectF(0.0, yOfPitch(pitch), width(), row), withOpacity(line, 0.18));
        }
    }
    paintGrid(painter, notesArea());
}

void RollView::paintKeys(QPainter* painter) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor blackKey = ink.lightness() < 128 ? ink : QColor(Qt::black);
    const QRectF area = notesArea();
    const double row = rowHeight();

    painter->save();
    painter->setClipRect(area);
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(QRectF(0.0, area.top(), KEYS_WIDTH, area.height()), Qt::white);
    QFont font = painter->font();
    font.setPixelSize(9);
    painter->setFont(font);
    for (int pitch = m_lowestPitch; pitch <= m_highestPitch; ++pitch) {
        const double y = yOfPitch(pitch);
        if (isBlackKey(pitch)) {
            painter->fillRect(QRectF(0.0, y, KEYS_WIDTH * 0.6, row), blackKey);
        } else if (pitch % 12 == 0 || pitch % 12 == 5) { // below C and F there is no black key
            painter->setPen(line);
            painter->drawLine(QPointF(0.0, y + row), QPointF(KEYS_WIDTH, y + row));
        }
        if (pitch % 12 == 0) {
            painter->setPen(Qt::black);
            painter->drawText(QRectF(0.0, y + row / 2.0 - 7.0, KEYS_WIDTH - 5.0, 14.0), Qt::AlignRight | Qt::AlignVCenter,
                              QString("C%1").arg(pitch / 12 - 1));
        }
    }
    painter->setPen(line);
    painter->drawLine(QPointF(KEYS_WIDTH, area.top()), QPointF(KEYS_WIDTH, area.bottom()));
    painter->restore();
}

//! Where the piece is being played
void RollView::paintPosition(QPainter* painter, double tick, double top, double bottom) const
{
    const double x = xOf(tick);
    if (x >= KEYS_WIDTH && x <= width()) {
        const QColor color = uiConfiguration()->currentTheme().values[ACCENT_COLOR].value<QColor>();
        painter->setPen(QPen(withOpacity(color, 0.7), 2.0));
        painter->drawLine(QPointF(x, top), QPointF(x, bottom));
    }
}
