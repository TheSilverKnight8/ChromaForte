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
#include "performanceview.h"

#include <cmath>
#include <limits>

#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/performance/editperformance.h"

#include "translation.h"

#include "log.h"

using namespace mu::notation;
using namespace mu::engraving;
using namespace muse;
using namespace muse::ui;

static constexpr double KEYS_WIDTH = 72.0;
static constexpr double RULER_HEIGHT = 24.0;
static constexpr double TEMPO_HEIGHT = 104.0;
static constexpr double LOUDNESS_HEIGHT = 92.0;
static constexpr double MIN_NOTES_HEIGHT = 80.0;
static constexpr double MIN_ROW_HEIGHT = 5.0;
static constexpr double MAX_ROW_HEIGHT = 16.0;
static constexpr double LANE_PADDING = 10.0;
static constexpr double RIGHT_MARGIN = 40.0;
static constexpr double MIN_SCALE = 8.0 / Constants::DIVISION; // pixels in a tick
static constexpr double MAX_SCALE = 800.0 / Constants::DIVISION;
static constexpr double DRAG_DISTANCE = 3.0;
static constexpr double GRAB_DISTANCE = 6.0;
static constexpr double END_WIDTH = 9.0; // the part of a bar that changes its length
static constexpr double POINT_RADIUS = 4.5;
static constexpr int MIN_LOUDNESS = 1;
static constexpr int MAX_LOUDNESS = 127;

static bool isBlackKey(int pitch)
{
    static constexpr bool IS_BLACK[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    return IS_BLACK[((pitch % 12) + 12) % 12];
}

static QColor withOpacity(QColor color, double opacity)
{
    color.setAlphaF(opacity);
    return color;
}

static double rounded(double value, int decimals)
{
    const double factor = std::pow(10.0, decimals);
    return std::round(value * factor) / factor;
}

PerformanceView::PerformanceView(QQuickItem* parent)
    : muse::uicomponents::QuickPaintedView(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
}

PerformanceView::~PerformanceView()
{
    if (m_isActive && isCurrent()) {
        performance()->setActive(false);
    }
}

void PerformanceView::load()
{
    m_isLoaded = true;

    globalContext()->currentNotationChanged().onNotify(this, [this]() {
        onNotationChanged();
    });

    uiConfiguration()->currentThemeChanged().onNotify(this, [this]() {
        update();
    });
    uiConfiguration()->fontChanged().onNotify(this, [this]() {
        update();
    });

    playbackController()->currentPlaybackPositionChanged().onReceive(this, [this](audio::secs_t secs, midi::tick_t) {
        if (!m_isActive || m_isRefreshScheduled || !score()) {
            return;
        }
        // The same time is a different place after a change of the tempo curve: then the place is kept, see refresh()
        if (std::abs(secs - m_playbackTime) < 0.002) {
            return;
        }
        m_playbackTime = secs;
        const int tick = score()->repeatList().utime2utick(secs + 0.0005);
        const bool hasMoved = std::abs(tick - m_playbackTick) > 1;
        m_playbackTick = tick;
        if (hasMoved && m_drag.type == DragType::None) {
            const double x = xOf(m_playbackTick);
            if (x < KEYS_WIDTH || x > width() - RIGHT_MARGIN) {
                setLeft(m_playbackTick - visibleTicks() * 0.05); // turn the page
            }
        }
        update();
    });

    onNotationChanged();
}

//! The score of this view is the open one, and is not being closed
bool PerformanceView::isCurrent() const
{
    const IMasterNotationPtr master = m_activeNotation.lock();
    return master && master->masterScore() && globalContext() && globalContext()->currentMasterNotation() == master;
}

MasterScore* PerformanceView::score() const
{
    const IMasterNotationPtr master = m_activeNotation.lock();
    return master ? master->masterScore() : nullptr;
}

Performance* PerformanceView::performance() const
{
    return score() ? score()->performance() : nullptr;
}

INotationPtr PerformanceView::notation() const
{
    const IMasterNotationPtr master = m_activeNotation.lock();
    return master ? master->notation() : nullptr;
}

const PerformanceTimeline* PerformanceView::timeline() const
{
    if (m_dragTimeline) {
        return m_dragTimeline.get();
    }
    return score() ? &score()->repeatList().timeline() : nullptr;
}

void PerformanceView::itemChange(ItemChange change, const ItemChangeData& value)
{
    if (change == ItemVisibleHasChanged) {
        onNotationChanged();
    }
    QuickPaintedView::itemChange(change, value);
}

void PerformanceView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QuickPaintedView::geometryChange(newGeometry, oldGeometry);
    setLeft(m_left);
    setTop(m_top);
}

//! The performance is played while its tab is open
void PerformanceView::onNotationChanged()
{
    if (!m_isLoaded) {
        return;
    }

    const IMasterNotationPtr master = isVisible() ? globalContext()->currentMasterNotation() : nullptr;
    if (!master || master != m_activeNotation.lock()) {
        setPerformanceActive(false);
        m_items.clear();
        m_indexes.clear();
        m_selected.clear();
        m_tempoTick.reset();
        m_drag = {};
        m_dragTimeline.reset();
        m_activeNotation = master;
        setPerformanceActive(true);
    }

    if (!m_isActive) {
        return;
    }

    const INotationPtr current = globalContext()->currentNotation();
    current->interaction()->selectionChanged().onNotify(this, [this]() {
        onScoreSelectionChanged();
    }, Asyncable::Mode::SetReplace);
}

void PerformanceView::setPerformanceActive(bool active)
{
    if (!isCurrent() || m_isActive == active) {
        m_isActive = false;
        return;
    }
    const IMasterNotationPtr master = m_activeNotation.lock();

    // The piece goes on from the same place in the music
    const RepeatList& repeats = master->masterScore()->repeatList();
    m_playbackTime = globalContext()->playbackState()->playbackPosition();
    m_playbackTick = repeats.utime2utick(m_playbackTime + 0.0005);

    m_isActive = active;
    master->masterScore()->performance()->setActive(active);

    if (active) {
        master->notation()->notationChanged().onNotify(this, [this]() {
            scheduleRefresh();
        }, Asyncable::Mode::SetReplace);
        master->playback()->tracksDataChanged().onReceive(this, [this](const InstrumentTrackIdSet&) {
            scheduleRefresh();
        }, Asyncable::Mode::SetReplace);
        refreshNow();
        onScoreSelectionChanged();
    }
    seekTick(m_playbackTick);
}

//! After a change of the timing, the time of the playback position is a different one
void PerformanceView::seekTick(int utick)
{
    const IMasterNotationPtr master = m_activeNotation.lock();
    if (!master || !master->masterScore()) {
        return;
    }
    static constexpr double SAME_TIME = 0.005; // seconds
    const audio::secs_t secs = master->masterScore()->repeatList().utick2utime(utick);
    m_playbackTick = utick;
    if (std::abs(secs - m_playbackTime) > SAME_TIME) {
        m_playbackTime = secs;
        dispatcher()->dispatch("rewind", actions::ActionData::make_arg1<secs_t>(secs));
    }
}

//! As with a click in the sheet music, the piece then plays from there
void PerformanceView::seekToSelection()
{
    if (!m_isActive || playbackController()->isPlaying()) {
        return;
    }
    std::optional<int> first;
    for (const NoteSounding& sounding : m_selected) {
        if (const Item* item = itemOf(sounding)) {
            const int start = std::min<int>(item->played.utick, item->from);
            first = first ? std::min(*first, start) : start;
        }
    }
    if (first) {
        seekTick(*first);
    }
}

void PerformanceView::scheduleRefresh()
{
    if (m_isRefreshScheduled || !m_isActive) {
        return;
    }
    m_isRefreshScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        refresh();
    });
}

//! The notes that are kept here may be gone after a change of the score
void PerformanceView::refresh()
{
    if (!m_isRefreshScheduled || !m_isActive) {
        m_isRefreshScheduled = false;
        return;
    }
    refreshNow();
    if (performance()->isActive()) {
        seekTick(m_playbackTick);
    }
}

void PerformanceView::refreshNow()
{
    m_isRefreshScheduled = false;
    if (m_isActive && score() && !performance()->isActive()) {
        return; // the score as written is being exported, nothing changes here
    }
    m_drag = {};
    m_dragTimeline.reset();
    m_items.clear();
    m_indexes.clear();
    if (!m_isActive || !score()) {
        return;
    }

    const std::vector<PerformedNote>& notes = performance()->performedNotes();
    m_items.reserve(notes.size());
    int lowest = 127;
    int highest = 0;
    for (const PerformedNote& played : notes) {
        Note* note = const_cast<Note*>(played.note);
        if (!note->eid().isValid()) {
            note->assignNewEID();
        }

        Item item;
        item.sounding = { note->eid(), played.pass, played.later };
        item.played = played;
        item.pitch = note->ppitch();
        const double start = played.start;
        const double duration = played.duration;
        item.writtenFrom = tickAt(start);
        item.writtenTo = tickAt(start + duration);
        item.from = performedFrom(item, played.change);
        item.to = performedTo(item, played.change);

        lowest = std::min(lowest, item.pitch);
        highest = std::max(highest, item.pitch);
        m_indexes[item.sounding] = m_items.size();
        m_items.push_back(item);
    }

    if (!m_items.empty()) {
        // At least two octaves, and some room above and below
        const int missing = std::max(0, 24 - (highest - lowest));
        m_lowestPitch = std::max(0, lowest - 2 - missing / 2);
        m_highestPitch = std::min(127, highest + 2 + (missing + 1) / 2);
    }

    for (auto it = m_selected.begin(); it != m_selected.end();) {
        it = m_indexes.find(*it) == m_indexes.end() ? m_selected.erase(it) : std::next(it);
    }

    setLeft(m_left);
    setTop(m_top);
    updateValues();
    update();
}

void PerformanceView::updateValues()
{
    const auto same = [](double a, double b) { return std::abs(a - b) < 0.05; };

    Values values;
    bool isFirst = true;
    for (const NoteSounding& sounding : m_selected) {
        const Item* item = itemOf(sounding);
        if (!item) {
            continue;
        }
        const NoteChange change = changeByDrag(*item);
        const double start = rounded(change.shift * item->played.tickDuration / 1000.0, 0);
        const double length = rounded(change.length * 100.0, 1);
        values.isChanged |= !change.isNone();
        if (isFirst) {
            values.start = start;
            values.length = length;
            values.loudness = change.loudness;
            isFirst = false;
        } else {
            values.isStartMixed |= !same(start, values.start);
            values.isLengthMixed |= !same(length, values.length);
            values.isLoudnessMixed |= change.loudness != values.loudness;
        }
    }

    if (m_tempoTick) {
        const PerformanceTimeline* time = timeline();
        const auto it = time ? std::find_if(time->points().begin(), time->points().end(), [this](const auto& p) {
            return p.utick == *m_tempoTick;
        }) : std::vector<PerformanceTimeline::Point>::const_iterator();
        if (time && it != time->points().end()) {
            values.tempo = rounded(it->tempo * 100.0, 1);
            values.isChanged = it->index != PerformanceTimeline::Point::NOT_STORED;
        } else {
            m_tempoTick.reset(); // it is gone, by undo
        }
    }

    m_values = values;
    emit valuesChanged();
}

//---------------------------------------------------------
//   Selection, in both halves of the tab
//---------------------------------------------------------

//! A note that is clicked in the sheet music is found here
void PerformanceView::onScoreSelectionChanged()
{
    if (!m_isActive || m_isSelectingInScore) {
        return;
    }
    if (m_isRefreshScheduled) {
        refreshNow();
    }

    const INotationPtr current = globalContext()->currentNotation();
    if (!current) {
        return;
    }

    m_selected.clear();
    const bool isPositionShown = m_playbackTick >= m_left && m_playbackTick <= m_left + visibleTicks();
    const double place = isPositionShown ? m_playbackTick : m_left + visibleTicks() / 2.0;
    const Item* nearest = nullptr;
    for (const Note* selected : current->interaction()->selection()->notes()) {
        // The notes that a tie goes on to are not played again
        const Note* note = selected->firstTiedNote();
        const Item* best = nullptr;
        for (const Item& item : m_items) {
            const bool isIt = item.played.note == note
                              || (item.played.note->tick() == note->tick() && item.pitch == note->ppitch()
                                  && item.played.note->staffIdx() == note->staffIdx() && current != notation());
            // In a repeat, the time that is nearest to the playback position, or to what is shown
            if (isIt && (!best || std::abs(item.from - place) < std::abs(best->from - place))) {
                best = &item;
            }
        }
        if (best) {
            m_selected.insert(best->sounding);
            if (!nearest || best->from < nearest->from) {
                nearest = best;
            }
        }
    }
    if (nearest) {
        m_tempoTick.reset();
        showTick(nearest->from, nearest->to);
        seekToSelection();
    }
    updateValues();
    update();
}

void PerformanceView::selectInScore()
{
    const INotationPtr current = globalContext()->currentNotation();
    if (!current || current != notation()) {
        return;
    }

    std::vector<EngravingItem*> notes;
    const Item* first = nullptr;
    for (const NoteSounding& sounding : m_selected) {
        const Item* item = itemOf(sounding);
        if (item) {
            notes.push_back(const_cast<Note*>(item->played.note));
            if (!first || item->from < first->from) {
                first = item;
            }
        }
    }
    std::sort(notes.begin(), notes.end());
    notes.erase(std::unique(notes.begin(), notes.end()), notes.end());

    m_isSelectingInScore = true;
    if (notes.empty()) {
        current->interaction()->clearSelection();
    } else {
        current->interaction()->select(notes, SelectType::REPLACE);
        current->interaction()->showItem(first->played.note);
    }
    m_isSelectingInScore = false;
}

void PerformanceView::selectAll()
{
    m_tempoTick.reset();
    for (const Item& item : m_items) {
        m_selected.insert(item.sounding);
    }
    selectInScore();
    updateValues();
    update();
}

void PerformanceView::clearSelection()
{
    m_tempoTick.reset();
    m_selected.clear();
    selectInScore();
    updateValues();
    update();
}

//---------------------------------------------------------
//   Changes
//---------------------------------------------------------

void PerformanceView::commit(PerformanceEdit edit, const TranslatableString& name)
{
    const INotationPtr current = notation();
    if (!current || !performance() || (edit.notes.empty() && !edit.tempo)) {
        return;
    }

    current->undoStack()->prepareChanges(name);
    score()->undo(new EditPerformance(performance(), std::move(edit)));
    current->undoStack()->commitChanges();
    if (m_isRefreshScheduled) {
        refresh();
    }
}

void PerformanceView::changeNotes(const std::function<NoteChange(const Item&)>& change, const TranslatableString& name)
{
    PerformanceEdit edit;
    for (const NoteSounding& sounding : m_selected) {
        const Item* item = itemOf(sounding);
        if (!item) {
            continue;
        }
        const NoteChange changed = change(*item);
        if (!(changed == item->played.change)) {
            edit.notes.push_back({ sounding, changed });
        }
    }
    commit(std::move(edit), name);
}

void PerformanceView::setStart(double milliseconds)
{
    changeNotes([milliseconds](const Item& item) {
        NoteChange change = item.played.change;
        change.shift = std::lround(std::max(milliseconds * 1000.0, -double(item.played.start)) / item.played.tickDuration);
        return change;
    }, TranslatableString("undoableAction", "Change when notes start"));
}

void PerformanceView::setLength(double percent)
{
    changeNotes([percent](const Item& item) {
        NoteChange change = item.played.change;
        change.length = std::clamp(rounded(percent / 100.0, 3), NoteChange::MIN_LENGTH, NoteChange::MAX_LENGTH);
        return change;
    }, TranslatableString("undoableAction", "Change how long notes sound"));
}

void PerformanceView::setLoudness(int loudness)
{
    changeNotes([loudness](const Item& item) {
        NoteChange change = item.played.change;
        change.loudness = std::clamp(item.played.loudness + loudness, MIN_LOUDNESS, MAX_LOUDNESS) - item.played.loudness;
        return change;
    }, TranslatableString("undoableAction", "Change loudness"));
}

void PerformanceView::setTempo(double percent)
{
    if (!m_tempoTick || !score()) {
        return;
    }
    m_drag.tempo = performance()->tempo();
    moveTempoPoint(*m_tempoTick, percent / 100.0);
    PerformanceEdit edit;
    if (m_drag.tempo != performance()->tempo()) {
        edit.tempo = m_drag.tempo;
    }
    m_dragTimeline.reset();
    commit(std::move(edit), TranslatableString("undoableAction", "Change tempo curve"));
}

void PerformanceView::setAsWritten()
{
    if (m_tempoTick) {
        removeTempoPoint();
    } else {
        changeNotes([](const Item&) { return NoteChange(); }, TranslatableString("undoableAction", "Set notes back to as written"));
    }
}

void PerformanceView::removeTempoPoint()
{
    const PerformanceTimeline* time = timeline();
    if (!time || !m_tempoTick) {
        return;
    }
    for (const PerformanceTimeline::Point& point : time->points()) {
        if (point.utick == *m_tempoTick && point.index != PerformanceTimeline::Point::NOT_STORED) {
            PerformanceEdit edit;
            edit.tempo = performance()->tempo();
            edit.tempo->erase(edit.tempo->begin() + point.index);
            commit(std::move(edit), TranslatableString("undoableAction", "Remove point from tempo curve"));
            return;
        }
    }
}

//! Moves the selected point, or makes one
void PerformanceView::moveTempoPoint(double tick, double tempo)
{
    const RepeatList& repeats = score()->repeatList();
    const PerformanceTimeline before(repeats, m_drag.tempo);
    const std::vector<PerformanceTimeline::Point>& points = before.points();

    size_t index = m_drag.tempo.size();
    if (m_tempoTick) {
        const auto it = std::find_if(points.begin(), points.end(), [this](const auto& p) { return p.utick == *m_tempoTick; });
        if (it != points.end()) {
            if (it->index != PerformanceTimeline::Point::NOT_STORED) {
                index = it->index;
            }
            // It stays between its neighbors, and the first and the last one stay at the start and the end
            if (it == points.begin() || std::next(it) == points.end()) {
                tick = it->utick;
            } else {
                tick = std::clamp<double>(tick, std::prev(it)->utick + 1, std::next(it)->utick - 1);
            }
        }
    }

    const int utick = std::clamp<int>(std::lround(tick), 0, before.ticks());
    const PerformanceTimeline::Bar* bar = before.barAt(utick);
    if (!bar) {
        return;
    }
    Measure* measure = const_cast<Measure*>(bar->measure);
    if (!measure->eid().isValid()) {
        measure->assignNewEID();
    }

    const TempoPoint point { measure->eid(), bar->pass, utick - bar->utick,
                             std::clamp(rounded(tempo, 3), TempoPoint::MIN, TempoPoint::MAX) };
    if (index < m_drag.tempo.size()) {
        m_drag.tempo[index] = point;
    } else {
        m_drag.tempo.push_back(point);
    }
    m_tempoTick = utick;
    m_dragTimeline = std::make_unique<PerformanceTimeline>(repeats, m_drag.tempo);
}

NoteChange PerformanceView::changeByDrag(const Item& item) const
{
    NoteChange change = item.played.change;
    const Item* held = itemOf(m_drag.note);
    if (!m_drag.isMoved || !held || m_selected.find(item.sounding) == m_selected.end()) {
        return change;
    }

    const double ticks = (m_drag.to.x() - m_drag.from.x()) / m_scale;
    switch (m_drag.type) {
    case DragType::Start: {
        const int earliest = -int(item.played.start / item.played.tickDuration);
        change.shift = std::max<int>(change.shift + std::lround(ticks), earliest);
        break;
    }
    case DragType::Length: {
        // The end of the note that is held follows the mouse, the others get longer by as much of their own length
        const double before = std::max(held->to - held->from, 1.0);
        const double after = std::max(before + ticks, 1.0);
        change.length = std::clamp(rounded(change.length * after / before, 2), NoteChange::MIN_LENGTH, NoteChange::MAX_LENGTH);
        break;
    }
    case DragType::Loudness: {
        const Areas a = areas();
        const double height = a.loudness.height() - 2.0 * LANE_PADDING;
        const int steps = std::lround((m_drag.from.y() - m_drag.to.y()) / height * MAX_LOUDNESS);
        change.loudness = std::clamp(item.loudness() + steps, MIN_LOUDNESS, MAX_LOUDNESS) - item.played.loudness;
        break;
    }
    default:
        break;
    }
    return change;
}

//---------------------------------------------------------
//   Places
//---------------------------------------------------------

double PerformanceView::tickAt(double microseconds) const
{
    return score()->repeatList().utime2utick(std::max(microseconds, 0.0) / 1000000.0);
}

double PerformanceView::performedFrom(const Item& item, const NoteChange& change) const
{
    return tickAt(item.played.start + change.shift * item.played.tickDuration);
}

double PerformanceView::performedTo(const Item& item, const NoteChange& change) const
{
    const double start = std::max(item.played.start + change.shift * item.played.tickDuration, 0.0);
    return tickAt(start + item.played.duration * change.length);
}

PerformanceView::Areas PerformanceView::areas() const
{
    // With little room, the two lanes give some of theirs to the notes
    const double lanes = TEMPO_HEIGHT + LOUDNESS_HEIGHT;
    const double room = height() - RULER_HEIGHT - MIN_NOTES_HEIGHT;
    const double part = std::clamp(room / lanes, 0.4, 1.0);

    Areas a;
    a.ruler = QRectF(0.0, 0.0, width(), RULER_HEIGHT);
    a.tempo = QRectF(0.0, a.ruler.bottom(), width(), TEMPO_HEIGHT * part);
    a.loudness = QRectF(0.0, height() - LOUDNESS_HEIGHT * part, width(), LOUDNESS_HEIGHT * part);
    a.notes = QRectF(0.0, a.tempo.bottom(), width(), std::max(a.loudness.top() - a.tempo.bottom(), 1.0));
    return a;
}

double PerformanceView::xOf(double tick) const
{
    return KEYS_WIDTH + (tick - m_left) * m_scale;
}

double PerformanceView::tickOf(double x) const
{
    return m_left + (x - KEYS_WIDTH) / m_scale;
}

double PerformanceView::totalTicks() const
{
    const PerformanceTimeline* time = timeline();
    return time ? time->ticks() : 0.0;
}

double PerformanceView::visibleTicks() const
{
    return std::max(width() - KEYS_WIDTH - RIGHT_MARGIN, 1.0) / m_scale;
}

double PerformanceView::rowHeight() const
{
    return std::clamp(areas().notes.height() / (m_highestPitch - m_lowestPitch + 1), MIN_ROW_HEIGHT, MAX_ROW_HEIGHT);
}

double PerformanceView::yOfPitch(int pitch) const
{
    return areas().notes.top() - m_top + (m_highestPitch - pitch) * rowHeight();
}

double PerformanceView::yOfTempo(double tempo) const
{
    const QRectF area = areas().tempo.adjusted(0.0, LANE_PADDING, 0.0, -LANE_PADDING);
    return area.bottom() - (tempo - TempoPoint::MIN) / (TempoPoint::MAX - TempoPoint::MIN) * area.height();
}

double PerformanceView::tempoOf(double y) const
{
    const QRectF area = areas().tempo.adjusted(0.0, LANE_PADDING, 0.0, -LANE_PADDING);
    const double tempo = TempoPoint::MIN + (area.bottom() - y) / area.height() * (TempoPoint::MAX - TempoPoint::MIN);
    return std::clamp(rounded(tempo, 2), TempoPoint::MIN, TempoPoint::MAX);
}

double PerformanceView::yOfLoudness(int loudness) const
{
    const QRectF area = areas().loudness.adjusted(0.0, LANE_PADDING, 0.0, -LANE_PADDING);
    return area.bottom() - double(loudness) / MAX_LOUDNESS * area.height();
}

void PerformanceView::setLeft(double tick)
{
    m_left = std::clamp(tick, 0.0, std::max(totalTicks() - visibleTicks(), 0.0));
    emit scrollChanged();
    update();
}

void PerformanceView::setTop(double top)
{
    const double all = (m_highestPitch - m_lowestPitch + 1) * rowHeight();
    m_top = std::clamp(top, 0.0, std::max(all - areas().notes.height(), 0.0));
    emit scrollChanged();
    update();
}

void PerformanceView::setScale(double scale, double x)
{
    x = std::max(x, KEYS_WIDTH);
    const double tick = tickOf(x);
    m_scale = std::clamp(scale, MIN_SCALE, MAX_SCALE);
    setLeft(tick - (x - KEYS_WIDTH) / m_scale);
}

void PerformanceView::showTick(double from, double to)
{
    const double visible = visibleTicks();
    if (from < m_left || std::min(to, from + visible) > m_left + visible) {
        setLeft(from - visible * 0.2);
    }
}

qreal PerformanceView::startHorizontalScrollPosition() const
{
    const double total = totalTicks();
    return total > 0.0 ? m_left / total : 0.0;
}

qreal PerformanceView::horizontalScrollbarSize() const
{
    const double total = totalTicks();
    return total > 0.0 ? std::min(visibleTicks() / total, 1.0) : 1.0;
}

qreal PerformanceView::startVerticalScrollPosition() const
{
    return m_top / ((m_highestPitch - m_lowestPitch + 1) * rowHeight());
}

qreal PerformanceView::verticalScrollbarSize() const
{
    return std::min(areas().notes.height() / ((m_highestPitch - m_lowestPitch + 1) * rowHeight()), 1.0);
}

void PerformanceView::scrollHorizontal(qreal position)
{
    setLeft(position * totalTicks());
}

void PerformanceView::scrollVertical(qreal position)
{
    setTop(position * (m_highestPitch - m_lowestPitch + 1) * rowHeight());
}

void PerformanceView::pinchToZoom(qreal factor, const QPointF& pos)
{
    setScale(m_scale * factor, pos.x());
}

const PerformanceView::Item* PerformanceView::itemOf(const NoteSounding& sounding) const
{
    const auto it = m_indexes.find(sounding);
    return it != m_indexes.end() ? &m_items[it->second] : nullptr;
}

const PerformanceView::Item* PerformanceView::itemAt(const QPointF& pos, bool* isEnd) const
{
    const double row = rowHeight();
    const double slack = std::max(0.0, (8.0 - row) / 2.0); // thin bars can be hit a little beside them
    const Item* best = nullptr;
    double bestDistance = std::numeric_limits<double>::max();
    for (const Item& item : m_items) {
        const double left = xOf(item.from);
        const double right = std::max(xOf(item.to), left + 3.0);
        const double top = yOfPitch(item.pitch);
        if (pos.x() < left - 2.0 || pos.x() > right + 3.0 || pos.y() < top - slack || pos.y() > top + row + slack) {
            continue;
        }
        double distance = std::abs(pos.y() - (top + row / 2.0));
        if (m_selected.find(item.sounding) != m_selected.end()) {
            distance -= row; // of two bars on top of each other, the selected one
        }
        if (distance < bestDistance) {
            best = &item;
            bestDistance = distance;
        }
    }
    if (best && isEnd) {
        const double left = xOf(best->from);
        const double right = std::max(xOf(best->to), left + 3.0);
        *isEnd = pos.x() > right - std::min(END_WIDTH, (right - left) / 3.0);
    }
    return best;
}

const PerformanceView::Item* PerformanceView::loudnessAt(const QPointF& pos) const
{
    const Item* best = nullptr;
    double bestDistance = std::numeric_limits<double>::max();
    for (const Item& item : m_items) {
        const double dx = std::abs(xOf(item.from) - pos.x());
        if (dx > GRAB_DISTANCE) {
            continue;
        }
        double distance = dx + std::abs(yOfLoudness(item.loudness()) - pos.y());
        if (m_selected.find(item.sounding) != m_selected.end()) {
            distance -= GRAB_DISTANCE;
        }
        if (distance < bestDistance) {
            best = &item;
            bestDistance = distance;
        }
    }
    return best;
}

const PerformanceTimeline::Point* PerformanceView::pointAt(const QPointF& pos) const
{
    const PerformanceTimeline* time = timeline();
    if (!time) {
        return nullptr;
    }
    const PerformanceTimeline::Point* best = nullptr;
    double bestDistance = POINT_RADIUS + GRAB_DISTANCE;
    for (const PerformanceTimeline::Point& point : time->points()) {
        const double distance = std::hypot(xOf(point.utick) - pos.x(), yOfTempo(point.tempo) - pos.y());
        if (distance < bestDistance) {
            best = &point;
            bestDistance = distance;
        }
    }
    return best;
}

//! Points of the tempo curve go to the beginning of a note, a beat or a sixteenth when they are put close to it
int PerformanceView::magnet(double tick) const
{
    static constexpr double DISTANCE = 5.0; // pixels
    double best = tick;
    double bestDistance = DISTANCE / m_scale;
    const auto consider = [&](double place) {
        const double distance = std::abs(place - tick);
        if (distance < bestDistance) {
            best = place;
            bestDistance = distance;
        }
    };
    const PerformanceTimeline* time = timeline();
    if (const PerformanceTimeline::Bar* bar = time ? time->barAt(std::max<int>(tick, 0)) : nullptr) {
        static constexpr int SIXTEENTH = Constants::DIVISION / 4;
        consider(bar->utick + std::round((tick - bar->utick) / SIXTEENTH) * SIXTEENTH);
        consider(bar->utick + bar->ticks);
    }
    for (const Item& item : m_items) {
        consider(item.played.utick);
    }
    return std::lround(best);
}

//---------------------------------------------------------
//   Mouse and keyboard
//---------------------------------------------------------

void PerformanceView::wheelEvent(QWheelEvent* event)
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

void PerformanceView::mousePressEvent(QMouseEvent* event)
{
    emit activeFocusRequested();
    forceActiveFocus();
    if (m_isRefreshScheduled) {
        refresh();
    }
    if (!m_isActive || !timeline() || timeline()->bars().empty()) {
        return;
    }

    const QPointF pos = event->position();
    const Areas a = areas();
    const bool isAdding = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);

    m_drag = {};
    m_drag.from = pos;
    m_drag.to = pos;

    if (a.ruler.contains(pos)) {
        m_drag.type = DragType::Seek;
        seekTick(std::clamp<double>(tickOf(pos.x()), 0.0, totalTicks()));
        return;
    }

    if (a.tempo.contains(pos)) {
        if (pos.x() < KEYS_WIDTH - GRAB_DISTANCE) {
            clearSelection();
            return;
        }
        m_selected.clear();
        selectInScore();
        m_drag.type = DragType::Tempo;
        m_drag.tempo = performance()->tempo();
        if (const PerformanceTimeline::Point* point = pointAt(pos)) {
            m_tempoTick = point->utick;
            m_wasPointMade = false;
        } else {
            m_tempoTick.reset();
            m_drag.isMoved = true;
            m_wasPointMade = true;
            moveTempoPoint(magnet(tickOf(pos.x())), tempoOf(pos.y()));
        }
        updateValues();
        update();
        return;
    }

    if (pos.x() < KEYS_WIDTH - GRAB_DISTANCE) {
        clearSelection();
        return;
    }

    const bool isLoudness = a.loudness.contains(pos);
    bool isEnd = false;
    const Item* item = isLoudness ? loudnessAt(pos) : itemAt(pos, &isEnd);
    if (!item) {
        if (isLoudness) {
            clearSelection();
            return;
        }
        m_drag.type = DragType::Select;
        m_tempoTick.reset();
        if (isAdding) {
            m_drag.selectedBefore = m_selected;
        } else {
            m_selected.clear();
        }
        updateValues();
        update();
        return;
    }

    m_tempoTick.reset();
    const NoteSounding sounding = item->sounding;
    const bool wasSelected = m_selected.find(sounding) != m_selected.end();
    if (isAdding && wasSelected) {
        m_selected.erase(sounding);
    } else {
        if (!isAdding && !wasSelected) {
            m_selected.clear();
        }
        m_selected.insert(sounding);
        m_drag.type = isLoudness ? DragType::Loudness : isEnd ? DragType::Length : DragType::Start;
        m_drag.note = sounding;
    }
    selectInScore();
    updateValues();
    update();
}

void PerformanceView::mouseMoveEvent(QMouseEvent* event)
{
    if (m_drag.type == DragType::None) {
        return;
    }

    m_drag.to = event->position();
    const QPointF moved = m_drag.to - m_drag.from;
    if (!m_drag.isMoved && std::max(std::abs(moved.x()), std::abs(moved.y())) < DRAG_DISTANCE) {
        return;
    }
    m_drag.isMoved = true;

    switch (m_drag.type) {
    case DragType::Seek:
        seekTick(std::clamp<double>(tickOf(m_drag.to.x()), 0.0, totalTicks()));
        break;
    case DragType::Tempo:
        moveTempoPoint(magnet(tickOf(m_drag.to.x())), tempoOf(m_drag.to.y()));
        updateValues();
        break;
    case DragType::Select:
        updateRubberBand();
        break;
    default:
        updateValues();
        break;
    }
    update();
}

void PerformanceView::updateRubberBand()
{
    const QRectF band = QRectF(m_drag.from, m_drag.to).normalized();
    const double row = rowHeight();
    m_selected = m_drag.selectedBefore;
    for (const Item& item : m_items) {
        const double left = xOf(item.from);
        const double top = yOfPitch(item.pitch);
        if (band.left() < std::max(xOf(item.to), left + 1.0) && band.right() > left && band.top() < top + row && band.bottom() > top) {
            m_selected.insert(item.sounding);
        }
    }
    updateValues();
}

void PerformanceView::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_drag.type == DragType::None) {
        return;
    }
    m_drag.to = event->position();

    if (m_drag.type == DragType::Select) {
        m_drag = {};
        selectInScore();
        seekToSelection();
        updateValues();
        update();
        return;
    }

    if (!m_drag.isMoved) {
        if (m_drag.type != DragType::Seek) {
            seekToSelection();
        }
        m_drag = {};
        update();
        return;
    }

    if (m_drag.type == DragType::Tempo) {
        PerformanceEdit edit;
        if (m_drag.tempo != performance()->tempo()) {
            edit.tempo = m_drag.tempo;
        }
        m_drag = {};
        m_dragTimeline.reset();
        commit(std::move(edit), TranslatableString("undoableAction", "Change tempo curve"));
    } else if (m_drag.type != DragType::Seek) {
        const TranslatableString name = m_drag.type == DragType::Start
                                        ? TranslatableString("undoableAction", "Change when notes start")
                                        : m_drag.type == DragType::Length
                                        ? TranslatableString("undoableAction", "Change how long notes sound")
                                        : TranslatableString("undoableAction", "Change loudness");
        changeNotes([this](const Item& item) { return changeByDrag(item); }, name);
        seekToSelection();
    }
    m_drag = {};
    m_dragTimeline.reset();
    updateValues();
    update();
}

void PerformanceView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (areas().tempo.contains(event->position())) {
        if (const PerformanceTimeline::Point* point = pointAt(event->position())) {
            // The first click of the two may just have made it: then this does not take it away again
            if (m_tempoTick && *m_tempoTick == point->utick && !m_wasPointMade) {
                removeTempoPoint();
            }
            return;
        }
    }
    mousePressEvent(event);
}

void PerformanceView::hoverMoveEvent(QHoverEvent* event)
{
    updateCursor(event->position());
}

void PerformanceView::updateCursor(const QPointF& pos)
{
    const Areas a = areas();
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (m_isActive && pos.x() >= KEYS_WIDTH - GRAB_DISTANCE) {
        bool isEnd = false;
        if (a.tempo.contains(pos)) {
            shape = pointAt(pos) ? Qt::SizeAllCursor : Qt::CrossCursor;
        } else if (a.loudness.contains(pos)) {
            shape = loudnessAt(pos) ? Qt::SizeVerCursor : Qt::ArrowCursor;
        } else if (a.notes.contains(pos) && itemAt(pos, &isEnd)) {
            shape = isEnd ? Qt::SplitHCursor : Qt::SizeHorCursor;
        }
    }
    setCursor(shape);
}

static bool isOwnKey(const QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
    case Qt::Key_Escape:
        return true;
    default:
        return event->matches(QKeySequence::SelectAll);
    }
}

bool PerformanceView::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride && isOwnKey(static_cast<QKeyEvent*>(event))) {
        event->accept();
        return true;
    }
    return QuickPaintedView::event(event);
}

void PerformanceView::keyPressEvent(QKeyEvent* event)
{
    if (!m_isActive || !isOwnKey(event)) {
        event->ignore();
        return;
    }
    if (m_isRefreshScheduled) {
        refresh();
    }

    if (event->matches(QKeySequence::SelectAll)) {
        selectAll();
    } else if (event->key() == Qt::Key_Escape) {
        if (m_drag.type != DragType::None) {
            m_drag = {}; // leaves everything as it was
            m_dragTimeline.reset();
            updateValues();
            update();
        } else {
            clearSelection();
        }
    } else {
        setAsWritten();
    }
}

//---------------------------------------------------------
//   Painting
//---------------------------------------------------------

void PerformanceView::paint(QPainter* painter)
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor paper = theme.values[BACKGROUND_SECONDARY_COLOR].value<QColor>();
    painter->fillRect(boundingRect(), paper);
    if (!m_isActive || !timeline()) {
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing);
    QFont font(QString::fromStdString(uiConfiguration()->fontFamily()));
    font.setPixelSize(uiConfiguration()->fontSize(FontSizeType::BODY));
    painter->setFont(font);

    const Areas a = areas();
    paintNotes(painter, a);
    paintTempo(painter, a);
    paintLoudness(painter, a);
    paintRuler(painter, a);

    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    painter->setPen(line);
    for (const double y : { a.ruler.bottom(), a.tempo.bottom(), a.loudness.top() }) {
        painter->drawLine(QPointF(0.0, y), QPointF(width(), y));
    }

    // Where the piece is being played
    const double x = xOf(m_playbackTick);
    if (x >= KEYS_WIDTH && x <= width()) {
        const QColor color = theme.values[ACCENT_COLOR].value<QColor>();
        painter->setPen(QPen(withOpacity(color, 0.7), 2.0));
        painter->drawLine(QPointF(x, a.ruler.top()), QPointF(x, a.loudness.bottom()));
    }

    if (m_drag.type == DragType::Select && m_drag.isMoved) {
        const QColor color = theme.values[ACCENT_COLOR].value<QColor>();
        painter->setPen(color);
        painter->setBrush(withOpacity(color, 0.12));
        painter->drawRect(QRectF(m_drag.from, m_drag.to).normalized());
    }
    paintDragText(painter);
}

void PerformanceView::paintGrid(QPainter* painter, const QRectF& area) const
{
    const QColor line = uiConfiguration()->currentTheme().values[STROKE_COLOR].value<QColor>();
    for (const PerformanceTimeline::Bar& bar : timeline()->bars()) {
        const double left = xOf(bar.utick);
        const double right = xOf(bar.utick + bar.ticks);
        if (right < KEYS_WIDTH || left > width()) {
            continue;
        }
        const Fraction timeSig = bar.measure->timesig();
        const int beat = std::max(Fraction(1, std::max(timeSig.denominator(), 1)).ticks(), 1);
        painter->setPen(QPen(withOpacity(line, 0.45), 1.0));
        if (beat * m_scale >= 12.0) {
            for (int tick = beat; tick < bar.ticks; tick += beat) {
                const double x = xOf(bar.utick + tick);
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

void PerformanceView::paintRuler(QPainter* painter, const Areas& a) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    painter->fillRect(a.ruler, theme.values[BUTTON_COLOR].value<QColor>());
    painter->save();
    painter->setClipRect(a.ruler.adjusted(KEYS_WIDTH, 0.0, 0.0, 0.0));
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor text = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QFontMetricsF metrics(painter->font());
    double free = -1.0;
    for (const PerformanceTimeline::Bar& bar : timeline()->bars()) {
        const double x = xOf(bar.utick);
        const double right = xOf(bar.utick + bar.ticks);
        if (right < KEYS_WIDTH || x > width()) {
            continue;
        }
        painter->setPen(QPen(line, 1.5));
        painter->drawLine(QPointF(x, a.ruler.top()), QPointF(x, a.ruler.bottom()));

        QString label = QString::number(bar.measure->no() + 1);
        if (bar.pass > 1) {
            //: A measure that is played again: its number, and how many times it has been played by then
            label = qtrc("performance", "%1 (time %2)").arg(label).arg(bar.pass);
        }
        const double at = std::max(x, KEYS_WIDTH) + 6.0;
        const double labelWidth = metrics.horizontalAdvance(label);
        if (at > free && (x >= KEYS_WIDTH || at + labelWidth < right)) {
            painter->setPen(text);
            painter->drawText(QRectF(at, a.ruler.top(), labelWidth + 4.0, a.ruler.height()), Qt::AlignVCenter | Qt::AlignLeft, label);
            free = at + labelWidth + 10.0;
        }
    }
    painter->restore();
}

void PerformanceView::paintTempo(QPainter* painter, const Areas& a) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor text = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor accent = theme.values[ACCENT_COLOR].value<QColor>();
    painter->fillRect(a.tempo, theme.values[BACKGROUND_PRIMARY_COLOR].value<QColor>());

    painter->save();
    painter->setClipRect(a.tempo.adjusted(KEYS_WIDTH - POINT_RADIUS - 2.0, 0.0, 0.0, 0.0));
    paintGrid(painter, a.tempo);
    for (int percent = 60; percent <= 140; percent += 20) {
        painter->setPen(percent == 100 ? QPen(line, 1.0, Qt::DashLine) : QPen(withOpacity(line, 0.45), 1.0));
        const double y = yOfTempo(percent / 100.0);
        painter->drawLine(QPointF(KEYS_WIDTH, y), QPointF(width(), y));
    }

    const PerformanceTimeline* time = timeline();
    const double from = std::max(xOf(0), KEYS_WIDTH - 10.0);
    const double to = std::min(xOf(time->ticks()), width() + 10.0);
    QPainterPath curve(QPointF(from, yOfTempo(time->tempoAt(tickOf(from)))));
    for (double x = from + 2.0; x < to; x += 2.0) {
        curve.lineTo(x, yOfTempo(time->tempoAt(tickOf(x))));
    }
    curve.lineTo(to, yOfTempo(time->tempoAt(tickOf(to))));
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(accent, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->drawPath(curve);
    for (const PerformanceTimeline::Point& point : time->points()) {
        const bool isSelected = m_tempoTick && *m_tempoTick == point.utick;
        painter->setBrush(isSelected ? accent : theme.values[BACKGROUND_PRIMARY_COLOR].value<QColor>());
        painter->drawEllipse(QPointF(xOf(point.utick), yOfTempo(point.tempo)), POINT_RADIUS, POINT_RADIUS);
    }
    painter->restore();

    painter->setPen(text);
    painter->drawText(QRectF(8.0, a.tempo.top() + 2.0, KEYS_WIDTH, 16.0), Qt::AlignLeft | Qt::AlignVCenter, qtrc("performance", "Tempo"));
    painter->save();
    QFont font = painter->font();
    font.setPixelSize(std::max(font.pixelSize() - 2, 8));
    painter->setFont(font);
    painter->setPen(withOpacity(text, 0.6));
    for (const int percent : { 60, 100, 140 }) {
        const double y = yOfTempo(percent / 100.0);
        if (y > a.tempo.top() + 20.0) {
            painter->drawText(QRectF(0.0, y - 8.0, KEYS_WIDTH - 9.0, 16.0), Qt::AlignRight | Qt::AlignVCenter,
                              QString::number(percent) + "%");
        }
    }
    painter->restore();
}

void PerformanceView::paintNotes(QPainter* painter, const Areas& a) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor accent = theme.values[ACCENT_COLOR].value<QColor>();
    const double row = rowHeight();

    painter->save();
    painter->setClipRect(a.notes);
    painter->setRenderHint(QPainter::Antialiasing, false);
    for (int pitch = m_lowestPitch; pitch <= m_highestPitch; ++pitch) {
        const QRectF rect(0.0, yOfPitch(pitch), width(), row);
        if (isBlackKey(pitch)) {
            painter->fillRect(rect, withOpacity(line, 0.18));
        }
    }
    paintGrid(painter, a.notes);

    painter->setRenderHint(QPainter::Antialiasing, true);
    const double barHeight = std::max(row - 1.0, 3.0);
    const bool isDragging = m_drag.isMoved && (m_drag.type == DragType::Start || m_drag.type == DragType::Length);
    const auto paintItem = [&](const Item& item, bool isSelected) {
        double from = item.from;
        double to = item.to;
        if (isDragging && isSelected) {
            const NoteChange change = changeByDrag(item);
            from = performedFrom(item, change);
            to = performedTo(item, change);
        }
        const double top = yOfPitch(item.pitch) + (row - barHeight) / 2.0;
        const auto rectOf = [&](double fromTick, double toTick) {
            const double x = xOf(fromTick);
            return QRectF(x, top, std::max(xOf(toTick) - x - 1.0, 2.0), barHeight);
        };
        const QRectF bar = rectOf(from, to);
        const QRectF written = rectOf(item.writtenFrom, item.writtenTo);
        if (std::max(bar.right(), written.right()) < KEYS_WIDTH || std::min(bar.left(), written.left()) > width()) {
            return;
        }
        // Louder notes are darker
        const double strength = 0.45 + 0.55 * std::clamp((item.loudness() - 20) / 90.0, 0.0, 1.0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(isSelected ? accent : withOpacity(ink, strength));
        painter->drawRoundedRect(bar, 2.0, 2.0);
        if (bar != written) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(withOpacity(ink, 0.7), 1.0, Qt::DashLine));
            painter->drawRoundedRect(written.adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);
        }
    };
    for (const Item& item : m_items) {
        if (m_selected.find(item.sounding) == m_selected.end()) {
            paintItem(item, false);
        }
    }
    for (const NoteSounding& sounding : m_selected) {
        if (const Item* item = itemOf(sounding)) {
            paintItem(*item, true);
        }
    }

    // The keys
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(QRectF(0.0, a.notes.top(), KEYS_WIDTH, a.notes.height()), Qt::white);
    const QColor blackKey = ink.lightness() < 128 ? ink : QColor(Qt::black);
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
    painter->drawLine(QPointF(KEYS_WIDTH, a.notes.top()), QPointF(KEYS_WIDTH, a.notes.bottom()));
    painter->restore();
}

void PerformanceView::paintLoudness(QPainter* painter, const Areas& a) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor accent = theme.values[ACCENT_COLOR].value<QColor>();
    painter->fillRect(a.loudness, theme.values[BACKGROUND_PRIMARY_COLOR].value<QColor>());

    painter->save();
    painter->setClipRect(a.loudness.adjusted(KEYS_WIDTH - 4.0, 0.0, 0.0, 0.0));
    paintGrid(painter, a.loudness);
    const bool isDragging = m_drag.isMoved && m_drag.type == DragType::Loudness;
    const double bottom = a.loudness.bottom() - 2.0;
    const auto paintItem = [&](const Item& item, bool isSelected) {
        const double x = xOf(isSelected && m_drag.type == DragType::Start ? performedFrom(item, changeByDrag(item)) : item.from);
        if (x < KEYS_WIDTH - 5.0 || x > width() + 5.0) {
            return;
        }
        const int loudness = isDragging && isSelected ? item.played.loudness + changeByDrag(item).loudness : item.loudness();
        const QColor color = isSelected ? accent : ink;
        const double y = yOfLoudness(std::clamp(loudness, MIN_LOUDNESS, MAX_LOUDNESS));
        if (loudness != item.played.loudness) {
            const double written = yOfLoudness(item.played.loudness);
            painter->setPen(QPen(withOpacity(ink, 0.7), 1.0, Qt::DashLine));
            painter->drawLine(QPointF(x - 5.0, written), QPointF(x + 6.0, written));
        }
        painter->setPen(QPen(color, 1.5));
        painter->drawLine(QPointF(x, y), QPointF(x, bottom));
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawEllipse(QPointF(x, y), 3.5, 3.5);
    };
    for (const Item& item : m_items) {
        if (m_selected.find(item.sounding) == m_selected.end()) {
            paintItem(item, false);
        }
    }
    for (const NoteSounding& sounding : m_selected) {
        if (const Item* item = itemOf(sounding)) {
            paintItem(*item, true);
        }
    }
    painter->restore();

    painter->setPen(ink);
    painter->drawText(QRectF(8.0, a.loudness.top() + 4.0, KEYS_WIDTH, 16.0), Qt::AlignLeft | Qt::AlignVCenter,
                      qtrc("performance", "Loudness"));
}

//! The value that is being changed, next to the mouse
void PerformanceView::paintDragText(QPainter* painter) const
{
    if (!m_drag.isMoved) {
        return;
    }

    QString text;
    const Item* item = itemOf(m_drag.note);
    const auto withSign = [](double value, int decimals) {
        return (value > 0.0 ? "+" : "") + QString::number(value, 'f', decimals);
    };
    switch (m_drag.type) {
    case DragType::Start:
        text = item ? withSign(changeByDrag(*item).shift * item->played.tickDuration / 1000.0, 0) + " ms" : QString();
        break;
    case DragType::Length:
        text = item ? QString::number(changeByDrag(*item).length * 100.0, 'f', 0) + "%" : QString();
        break;
    case DragType::Loudness:
        text = item ? withSign(changeByDrag(*item).loudness, 0) : QString();
        break;
    case DragType::Tempo:
        text = QString::number(m_values.tempo, 'f', 0) + "%";
        break;
    default:
        break;
    }
    if (text.isEmpty()) {
        return;
    }

    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const double textWidth = QFontMetricsF(painter->font()).horizontalAdvance(text) + 12.0;
    QRectF rect(m_drag.to.x() + 14.0, m_drag.to.y() - 28.0, textWidth, 20.0);
    rect.moveLeft(std::clamp(rect.left(), KEYS_WIDTH, std::max(width() - textWidth, KEYS_WIDTH)));
    rect.moveTop(std::max(rect.top(), 0.0));
    painter->setPen(theme.values[STROKE_COLOR].value<QColor>());
    painter->setBrush(theme.values[POPUP_BACKGROUND_COLOR].value<QColor>());
    painter->drawRoundedRect(rect, 3.0, 3.0);
    painter->setPen(theme.values[FONT_PRIMARY_COLOR].value<QColor>());
    painter->drawText(rect, Qt::AlignCenter, text);
}
