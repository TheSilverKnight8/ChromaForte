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
#pragma once

#include <vector>

#include "uicomponents/qml/Muse/UiComponents/quickpaintedview.h"

#include "modularity/ioc.h"
#include "ui/iuiconfiguration.h"

namespace mu::engraving {
class Measure;
}

namespace mu::notation {
//! Chromaforte: what the lower half of the Performance tab (SPEC 5) and the piano roll (SPEC 6) have in common:
//! a row for each key of the piano, time from left to right in ticks, the bar numbers on top, scrolling and zoom.
class RollView : public muse::uicomponents::QuickPaintedView, public muse::Contextable
{
    Q_OBJECT
    QML_ELEMENT;
    QML_UNCREATABLE("Not creatable as it is an abstract base class")

    Q_PROPERTY(qreal startHorizontalScrollPosition READ startHorizontalScrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalScrollbarSize READ horizontalScrollbarSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal startVerticalScrollPosition READ startVerticalScrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal verticalScrollbarSize READ verticalScrollbarSize NOTIFY scrollChanged)

public:
    explicit RollView(double minRowHeight, QQuickItem* parent = nullptr);

    Q_INVOKABLE void scrollHorizontal(qreal position);
    Q_INVOKABLE void scrollVertical(qreal position);
    Q_INVOKABLE void pinchToZoom(qreal factor, const QPointF& pos);

    qreal startHorizontalScrollPosition() const;
    qreal horizontalScrollbarSize() const;
    qreal startVerticalScrollPosition() const;
    qreal verticalScrollbarSize() const;

signals:
    void scrollChanged();

protected:
    muse::GlobalInject<muse::ui::IUiConfiguration> uiConfiguration;

    static constexpr double KEYS_WIDTH = 72.0;
    static constexpr double RULER_HEIGHT = 24.0;
    static constexpr double RIGHT_MARGIN = 40.0;

    //! A measure of the piece, at its place in this view
    struct Bar {
        double tick = 0.0;
        double ticks = 0.0;
        const engraving::Measure* measure = nullptr;
        int pass = 1; // how many times it has been played by then
    };

    virtual double totalTicks() const = 0;
    virtual QRectF notesArea() const = 0;
    virtual std::vector<Bar> bars() const = 0;

    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void wheelEvent(QWheelEvent* event) override;

    void updateOnUiChanges(muse::async::Asyncable* receiver);

    double xOf(double tick) const;
    double tickOf(double x) const;
    double visibleTicks() const;
    double rowHeight() const;
    double yOfPitch(int pitch) const; // the top of its row
    void setLeft(double tick);
    void setScale(double scale, double x);
    void setTop(double top);
    void showTick(double from, double to);
    void turnPage(double tick);
    void setPitches(int lowest, int highest);

    static QColor withOpacity(QColor color, double opacity);
    void preparePainter(QPainter* painter) const;
    void paintRuler(QPainter* painter, const QRectF& area) const;
    void paintGrid(QPainter* painter, const QRectF& area) const;
    void paintRows(QPainter* painter) const;
    void paintKeys(QPainter* painter) const;
    void paintPosition(QPainter* painter, double tick, double top, double bottom) const;

    double m_scale = 0.125; // pixels in a tick
    double m_left = 0.0; // tick
    double m_top = 0.0; // pixels
    int m_lowestPitch = 48;
    int m_highestPitch = 84;

private:
    double rowsHeight() const;

    const double m_minRowHeight;
};
}
