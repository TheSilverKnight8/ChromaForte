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

#include <functional>
#include <memory>
#include <optional>
#include <unordered_set>

#include "uicomponents/qml/Muse/UiComponents/quickpaintedview.h"

#include "async/asyncable.h"
#include "modularity/ioc.h"

#include "actions/iactionsdispatcher.h"
#include "context/iglobalcontext.h"
#include "engraving/performance/performance.h"
#include "global/types/translatablestring.h"
#include "notation/imasternotation.h"
#include "playback/iplaybackcontroller.h"
#include "ui/iuiconfiguration.h"

namespace mu::notation {
//! Chromaforte: the lower half of the Performance tab (SPEC 5), from top to bottom: the bar numbers, the tempo curve,
//! a bar for each note, and the loudness of each note. It shows the piece in the order it is played.
class PerformanceView : public muse::uicomponents::QuickPaintedView, public muse::Contextable, public muse::async::Asyncable
{
    Q_OBJECT
    QML_ELEMENT;

    Q_PROPERTY(qreal startHorizontalScrollPosition READ startHorizontalScrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalScrollbarSize READ horizontalScrollbarSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal startVerticalScrollPosition READ startVerticalScrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal verticalScrollbarSize READ verticalScrollbarSize NOTIFY scrollChanged)

    // What is selected. A value is mixed when the selected notes do not agree.
    Q_PROPERTY(bool hasNotes READ hasNotes NOTIFY valuesChanged)
    Q_PROPERTY(bool hasTempoPoint READ hasTempoPoint NOTIFY valuesChanged)
    Q_PROPERTY(bool isChanged READ isChanged NOTIFY valuesChanged)
    Q_PROPERTY(double start READ start NOTIFY valuesChanged) // milliseconds after the written place
    Q_PROPERTY(bool isStartMixed READ isStartMixed NOTIFY valuesChanged)
    Q_PROPERTY(double length READ length NOTIFY valuesChanged) // percent
    Q_PROPERTY(bool isLengthMixed READ isLengthMixed NOTIFY valuesChanged)
    Q_PROPERTY(int loudness READ loudness NOTIFY valuesChanged) // more or less than written
    Q_PROPERTY(bool isLoudnessMixed READ isLoudnessMixed NOTIFY valuesChanged)
    Q_PROPERTY(double tempo READ tempo NOTIFY valuesChanged) // percent

    muse::GlobalInject<muse::ui::IUiConfiguration> uiConfiguration;
    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };
    muse::ContextInject<muse::actions::IActionsDispatcher> dispatcher = { this };

public:
    explicit PerformanceView(QQuickItem* parent = nullptr);
    ~PerformanceView() override;

    Q_INVOKABLE void load();

    Q_INVOKABLE void scrollHorizontal(qreal position);
    Q_INVOKABLE void scrollVertical(qreal position);
    Q_INVOKABLE void pinchToZoom(qreal factor, const QPointF& pos);

    Q_INVOKABLE void setStart(double milliseconds);
    Q_INVOKABLE void setLength(double percent);
    Q_INVOKABLE void setLoudness(int change);
    Q_INVOKABLE void setTempo(double percent);
    Q_INVOKABLE void setAsWritten();

    qreal startHorizontalScrollPosition() const;
    qreal horizontalScrollbarSize() const;
    qreal startVerticalScrollPosition() const;
    qreal verticalScrollbarSize() const;

    bool hasNotes() const { return !m_selected.empty(); }
    bool hasTempoPoint() const { return m_tempoTick.has_value(); }
    bool isChanged() const { return m_values.isChanged; }
    double start() const { return m_values.start; }
    bool isStartMixed() const { return m_values.isStartMixed; }
    double length() const { return m_values.length; }
    bool isLengthMixed() const { return m_values.isLengthMixed; }
    int loudness() const { return m_values.loudness; }
    bool isLoudnessMixed() const { return m_values.isLoudnessMixed; }
    double tempo() const { return m_values.tempo; }

    void paint(QPainter* painter) override;

signals:
    void scrollChanged();
    void valuesChanged();
    void activeFocusRequested();

private:
    struct Item {
        engraving::NoteSounding sounding;
        engraving::PerformedNote played;
        int pitch = 0;
        double writtenFrom = 0.0; // ticks, without the change
        double writtenTo = 0.0;
        double from = 0.0; // ticks, with it
        double to = 0.0;

        int loudness() const { return played.loudness + played.change.loudness; }
    };

    struct Areas {
        QRectF ruler;
        QRectF tempo;
        QRectF notes;
        QRectF loudness;
    };

    enum class DragType {
        None,
        Start,
        Length,
        Loudness,
        Tempo,
        Select,
        Seek
    };

    struct Drag {
        DragType type = DragType::None;
        QPointF from;
        QPointF to;
        bool isMoved = false;
        engraving::NoteSounding note; // the one the mouse holds
        engraving::TempoPoints tempo;
        std::unordered_set<engraving::NoteSounding, engraving::NoteSoundingHash> selectedBefore;
    };

    struct Values {
        bool isChanged = false;
        double start = 0.0;
        bool isStartMixed = false;
        double length = 100.0;
        bool isLengthMixed = false;
        int loudness = 0;
        bool isLoudnessMixed = false;
        double tempo = 100.0;
    };

    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;

    engraving::MasterScore* score() const;
    engraving::Performance* performance() const;
    INotationPtr notation() const;

    void onNotationChanged();
    bool isCurrent() const;
    void setPerformanceActive(bool active);
    void scheduleRefresh();
    void refresh();
    void refreshNow();
    void updateValues();
    void onScoreSelectionChanged();
    void selectInScore();

    void commit(engraving::PerformanceEdit edit, const muse::TranslatableString& name);
    void changeNotes(const std::function<engraving::NoteChange(const Item&)>& change, const muse::TranslatableString& name);
    engraving::NoteChange changeByDrag(const Item& item) const;
    void removeTempoPoint();
    void selectAll();
    void clearSelection();

    double tickAt(double microseconds) const;
    double performedFrom(const Item& item, const engraving::NoteChange& change) const;
    double performedTo(const Item& item, const engraving::NoteChange& change) const;
    void seekTick(int utick);
    void seekToSelection();

    // Places in the view
    Areas areas() const;
    double xOf(double tick) const;
    double tickOf(double x) const;
    double totalTicks() const;
    double visibleTicks() const;
    double rowHeight() const;
    double yOfPitch(int pitch) const; // the top of its row
    double yOfTempo(double tempo) const;
    double tempoOf(double y) const;
    double yOfLoudness(int loudness) const;
    void setLeft(double tick);
    void setScale(double scale, double x);
    void setTop(double top);
    void showTick(double from, double to);

    const Item* itemAt(const QPointF& pos, bool* isEnd = nullptr) const;
    const Item* itemOf(const engraving::NoteSounding& sounding) const;
    const Item* loudnessAt(const QPointF& pos) const;
    const engraving::PerformanceTimeline::Point* pointAt(const QPointF& pos) const;
    const engraving::PerformanceTimeline* timeline() const;
    int magnet(double tick) const;
    void moveTempoPoint(double tick, double tempo);
    void updateCursor(const QPointF& pos);
    void updateRubberBand();

    void paintRuler(QPainter* painter, const Areas& a) const;
    void paintTempo(QPainter* painter, const Areas& a) const;
    void paintNotes(QPainter* painter, const Areas& a) const;
    void paintLoudness(QPainter* painter, const Areas& a) const;
    void paintGrid(QPainter* painter, const QRectF& area) const;
    void paintDragText(QPainter* painter) const;

    bool m_isLoaded = false;
    bool m_isActive = false;
    bool m_isRefreshScheduled = false;
    bool m_isSelectingInScore = false;
    std::weak_ptr<IMasterNotation> m_activeNotation;

    std::vector<Item> m_items;
    std::unordered_map<engraving::NoteSounding, size_t, engraving::NoteSoundingHash> m_indexes;
    std::unordered_set<engraving::NoteSounding, engraving::NoteSoundingHash> m_selected;
    std::optional<int> m_tempoTick; // the selected point of the tempo curve
    bool m_wasPointMade = false; // by the last press
    std::unique_ptr<engraving::PerformanceTimeline> m_dragTimeline;
    Values m_values;
    Drag m_drag;

    double m_scale = 0.125; // pixels in a tick
    double m_left = 0.0; // tick
    double m_top = 0.0; // pixels
    int m_lowestPitch = 48;
    int m_highestPitch = 84;
    double m_playbackTime = 0.0; // seconds, as it was last heard of or asked for
    int m_playbackTick = 0;
};
}
