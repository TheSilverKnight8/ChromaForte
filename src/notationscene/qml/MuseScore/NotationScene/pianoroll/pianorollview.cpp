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
#include "pianorollview.h"

#include <algorithm>

#include <QPainter>
#include <QTimer>

#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/score.h"
#include "engraving/dom/select.h"

#include "log.h"

using namespace mu::notation;
using namespace mu::engraving;
using namespace muse;
using namespace muse::ui;

static constexpr double MIN_ROW_HEIGHT = 3.0; // so that most pieces fit without scrolling up and down

PianoRollView::PianoRollView(QQuickItem* parent)
    : RollView(MIN_ROW_HEIGHT, parent)
{
}

void PianoRollView::load()
{
    m_isLoaded = true;

    globalContext()->currentNotationChanged().onNotify(this, [this]() {
        onNotationChanged();
    });

    updateOnUiChanges(this);

    playbackController()->currentPlaybackPositionChanged().onReceive(this, [this](audio::secs_t, midi::tick_t tick) {
        const int previous = m_playbackTick;
        m_playbackTick = int(tick);
        if (!score() || m_isRefreshScheduled || m_playbackTick == previous) {
            return;
        }
        turnPage(m_playbackTick);
        update();
    });

    onNotationChanged();
}

void PianoRollView::itemChange(ItemChange change, const ItemChangeData& value)
{
    if (change == ItemVisibleHasChanged) {
        onNotationChanged();
    }
    RollView::itemChange(change, value);
}

//! Null while the piano roll is closed, and when the score is being closed
Score* PianoRollView::score() const
{
    const INotationPtr notation = m_notation.lock();
    if (!notation || !globalContext() || globalContext()->currentNotation() != notation) {
        return nullptr;
    }
    return notation->elements()->msScore();
}

void PianoRollView::onNotationChanged()
{
    if (!m_isLoaded) {
        return;
    }

    const INotationPtr previous = m_notation.lock();
    const INotationPtr current = isVisible() ? globalContext()->currentNotation() : nullptr;
    if (previous && previous != current) {
        previous->notationChanged().disconnect(this);
        previous->interaction()->selectionChanged().disconnect(this);
    }
    m_notation = current;
    if (current && previous != current) {
        current->notationChanged().onNotify(this, [this]() {
            scheduleRefresh();
        }, Asyncable::Mode::SetReplace);
        current->interaction()->selectionChanged().onNotify(this, [this]() {
            if (!m_isRefreshScheduled) {
                updateSelection();
                showSelection();
            }
        }, Asyncable::Mode::SetReplace);
        m_playbackTick = int(current->masterNotation()->playback()->secToTick(globalContext()->playbackState()->playbackPosition()));
    }

    refresh();
    turnPage(m_playbackTick);
}

void PianoRollView::scheduleRefresh()
{
    if (m_isRefreshScheduled) {
        return;
    }
    m_isRefreshScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_isRefreshScheduled) {
            refresh();
            showSelection();
        }
    });
}

void PianoRollView::refresh()
{
    m_isRefreshScheduled = false;
    m_notes = PianoRollNotes::fromScore(score());

    if (!m_notes.notes.empty()) {
        const auto [lowest, highest] = std::minmax_element(m_notes.notes.begin(), m_notes.notes.end(), [](const auto& a, const auto& b) {
            return a.pitch < b.pitch;
        });
        setPitches(lowest->pitch, highest->pitch);
    }
    updateSelection();
    setLeft(m_left);
    setTop(m_top);
}

//! What is selected in the sheet music has the same color here
void PianoRollView::updateSelection()
{
    m_selected.clear();
    if (const Score* current = score()) {
        for (const Note* note : current->selection().noteList()) {
            const auto it = m_notes.indexes.find(note);
            if (it != m_notes.indexes.end()) {
                m_selected.insert(it->second);
            }
        }
    }
    update();
}

void PianoRollView::showSelection()
{
    if (m_selected.empty() || playbackController()->isPlaying()) {
        return;
    }
    const PianoRollNote* first = nullptr;
    int to = 0;
    for (const size_t index : m_selected) {
        const PianoRollNote& note = m_notes.notes[index];
        if (!first || note.from < first->from) {
            first = &note;
        }
        to = std::max(to, note.to);
    }
    showTick(first->from, to);

    const QRectF area = notesArea();
    const double y = yOfPitch(first->pitch);
    if (y < area.top() || y + rowHeight() > area.bottom()) {
        setTop(m_top + y - area.center().y());
    }
}

double PianoRollView::totalTicks() const
{
    const Score* current = score();
    return current && current->lastMeasure() ? current->lastMeasure()->endTick().ticks() : 0.0;
}

QRectF PianoRollView::notesArea() const
{
    return QRectF(0.0, RULER_HEIGHT, width(), std::max(height() - RULER_HEIGHT, 1.0));
}

std::vector<RollView::Bar> PianoRollView::bars() const
{
    std::vector<Bar> result;
    const Score* current = score();
    for (const Measure* measure = current ? current->firstMeasure() : nullptr; measure; measure = measure->nextMeasure()) {
        result.push_back({ double(measure->tick().ticks()), double(measure->ticks().ticks()), measure });
    }
    return result;
}

void PianoRollView::paint(QPainter* painter)
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor paper = theme.values[BACKGROUND_SECONDARY_COLOR].value<QColor>();
    painter->fillRect(boundingRect(), paper);
    if (!score()) {
        return;
    }

    preparePainter(painter);

    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor accent = theme.values[ACCENT_COLOR].value<QColor>();
    const QRectF area = notesArea();
    const double row = rowHeight();

    painter->save();
    painter->setClipRect(area);
    paintRows(painter);
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    const auto paintNote = [&](const PianoRollNote& note, const QColor& color) {
        const double left = xOf(note.from);
        const double right = xOf(note.to);
        if (right < KEYS_WIDTH || left > width()) {
            return;
        }
        // The gap before and after it keeps notes on the same key apart
        const double gap = row >= 6.0 ? 1.0 : 0.0; // between the rows, when they are high enough
        const QRectF bar(left + 0.5, yOfPitch(note.pitch), std::max(right - left - 1.0, 2.0), row - gap);
        painter->fillRect(bar.adjusted(-1.0, 0.0, 1.0, 0.0), paper);
        painter->setBrush(color);
        painter->drawRoundedRect(bar, 1.5, 1.5);
    };
    for (size_t i = 0; i < m_notes.notes.size(); ++i) {
        if (m_selected.find(i) == m_selected.end()) {
            paintNote(m_notes.notes[i], ink);
        }
    }
    for (const size_t i : m_selected) {
        paintNote(m_notes.notes[i], accent);
    }
    painter->restore();

    paintKeys(painter);
    paintRuler(painter, QRectF(0.0, 0.0, width(), RULER_HEIGHT));
    painter->setPen(theme.values[STROKE_COLOR].value<QColor>());
    painter->drawLine(QPointF(0.0, RULER_HEIGHT), QPointF(width(), RULER_HEIGHT));
    paintPosition(painter, m_playbackTick, 0.0, height());
}
