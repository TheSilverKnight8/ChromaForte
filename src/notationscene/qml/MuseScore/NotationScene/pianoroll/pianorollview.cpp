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
#include <cmath>
#include <map>

#include <QPainter>
#include <QTimer>

#include "async/notifylist.h"

#include "engraving/dom/masterscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/select.h"

#include "log.h"

using namespace mu::notation;
using namespace mu::engraving;
using namespace muse;
using namespace muse::ui;

// The keys of a piano. There are more of them only for a piece that needs them.
static constexpr int LOWEST_KEY = 21;
static constexpr int HIGHEST_KEY = 108;

static constexpr double SLOWEST_FALL = 20.0; // pixels in a second
static constexpr double FASTEST_FALL = 600.0;

static constexpr double ROUNDING = 0.001; // seconds
static constexpr double MAX_AHEAD = 0.1; // how long the notes go on without news from the audio engine
static constexpr double MAX_DIFFERENCE = 0.1; // a larger one is a jump: a click in the score, or a loop

static const QColor WHITE_KEY(0xFF, 0xFF, 0xFF);
static const QColor BRIGHT_BLUE(0x4A, 0x90, 0xE8); // navy, where navy itself could not be seen

static bool isDark(const QColor& color)
{
    return color.lightness() < 128;
}

static QColor withOpacity(QColor color, double opacity)
{
    color.setAlphaF(opacity);
    return color;
}

PianoRollView::PianoRollView(QQuickItem* parent)
    : muse::uicomponents::QuickPaintedView(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void PianoRollView::load()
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

    playbackController()->isPlayingChanged().onNotify(this, [this]() {
        updateIsPlaying();
    });
    playbackController()->currentPlaybackPositionChanged().onReceive(this, [this](audio::secs_t time, midi::tick_t) {
        onPlaybackPositionChanged(time);
    });

    onNotationChanged();
}

void PianoRollView::itemChange(ItemChange change, const ItemChangeData& value)
{
    if (change == ItemVisibleHasChanged) {
        onNotationChanged();
    }
    QuickPaintedView::itemChange(change, value);
}

//! Null while the piano roll is closed, and when the score is being closed
MasterScore* PianoRollView::score() const
{
    const INotationPtr notation = m_notation.lock();
    if (!notation || !globalContext() || globalContext()->currentNotation() != notation) {
        return nullptr;
    }
    return notation->masterNotation()->masterScore();
}

void PianoRollView::onNotationChanged()
{
    if (!m_isLoaded) {
        return;
    }

    const INotationPtr previous = m_notation.lock();
    const INotationPtr current = isVisible() ? globalContext()->currentNotation() : nullptr;
    if (previous && previous != current) {
        previous->interaction()->selectionChanged().disconnect(this);
        previous->masterNotation()->playback()->tracksDataChanged().disconnect(this);
    }
    m_notation = current;
    if (current && previous != current) {
        current->interaction()->selectionChanged().onNotify(this, [this]() {
            if (!m_isRefreshScheduled) {
                updateSelection();
                showSelection();
            }
        }, Asyncable::Mode::SetReplace);
        current->masterNotation()->playback()->tracksDataChanged().onReceive(this, [this](const InstrumentTrackIdSet&) {
            scheduleRefresh();
        }, Asyncable::Mode::SetReplace);
        m_playbackTime = globalContext()->playbackState()->playbackPosition();
    }

    refresh();
    updateIsPlaying();
    setTime(m_playbackTime);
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
    m_notes = {};
    m_lines.clear();

    if (const MasterScore* current = score()) {
        const INotationPtr notation = m_notation.lock();
        const INotationPlaybackPtr playback = notation->masterNotation()->playback();

        // A part shows only its own instruments
        std::vector<ID> partIds;
        for (const Part* part : notation->parts()->partList()) {
            if (!part->hasDrumStaff()) {
                partIds.push_back(part->id());
            }
        }

        std::vector<mpe::PlaybackEventsMap> events;
        for (const InstrumentTrackId& trackId : playback->existingTrackIdSet()) {
            if (muse::contains(partIds, trackId.partId) && !playback->isChordSymbolsTrack(trackId)) {
                events.push_back(playback->trackPlaybackData(trackId).originEvents);
            }
        }
        std::vector<const mpe::PlaybackEventsMap*> tracks;
        for (const mpe::PlaybackEventsMap& map : events) {
            tracks.push_back(&map);
        }
        m_notes = PianoRollNotes::fromPlayback(current, tracks);
        m_lines = pianoRollLines(current);
    }

    updateKeys();
    updateSelection();
    setTime(m_time);
}

//---------------------------------------------------------
//   Selection
//---------------------------------------------------------

//! What is selected in the sheet music is marked here
void PianoRollView::updateSelection()
{
    m_selected.clear();
    if (const MasterScore* master = score()) {
        for (const Note* selected : m_notation.lock()->elements()->msScore()->selection().noteList()) {
            const EngravingItem* linked = selected->score() == master ? selected : selected->findLinkedInScore(master);
            if (linked && linked->isNote()) {
                // The notes that a tie goes on to are not played again
                m_selected.insert(linked);
                m_selected.insert(toNote(linked)->firstTiedNote());
            }
        }
    }
    update();
}

//! In a repeat, the time that is nearest to the playback position
void PianoRollView::showSelection()
{
    if (m_selected.empty() || m_isPlaying) {
        return;
    }
    const PianoRollNote* nearest = nullptr;
    for (const PianoRollNote& note : m_notes.notes) {
        if (m_selected.find(note.source) != m_selected.end()
            && (!nearest || std::abs(note.chordTime - m_playbackTime) < std::abs(nearest->chordTime - m_playbackTime))) {
            nearest = &note;
        }
    }
    if (nearest) {
        setTime(nearest->chordTime);
    }
}

//---------------------------------------------------------
//   Playback
//---------------------------------------------------------

void PianoRollView::updateIsPlaying()
{
    const bool isPlaying = score() && playbackController()->isPlaying();
    if (isPlaying == m_isPlaying) {
        return;
    }
    m_isPlaying = isPlaying;
    m_sincePlaybackTime.invalidate(); // with a count-in, the notes wait for it
    m_sinceFrame.invalidate();
    setTime(m_playbackTime);
    emit isPlayingChanged();
}

void PianoRollView::onPlaybackPositionChanged(double time)
{
    const bool hasMoved = time != m_playbackTime;
    m_playbackTime = time;
    if (m_isPlaying) {
        if (hasMoved) {
            m_sincePlaybackTime.start();
        }
    } else if (hasMoved && score() && !m_isRefreshScheduled) {
        setTime(time);
    }
}

//! The audio engine sends the time in small steps that are not quite regular. Between them the notes go on evenly.
void PianoRollView::advance()
{
    if (!m_isPlaying || !m_sincePlaybackTime.isValid()) {
        return;
    }
    const double expected = m_playbackTime + std::min(m_sincePlaybackTime.nsecsElapsed() / 1e9, MAX_AHEAD);
    const double frame = m_sinceFrame.isValid() ? m_sinceFrame.nsecsElapsed() / 1e9 : 0.0;
    m_sinceFrame.start();

    const double time = m_time + frame;
    const double difference = expected - time;
    if (std::abs(difference) > MAX_DIFFERENCE) {
        setTime(expected);
    } else {
        setTime(std::max(time + difference * std::min(frame * 4.0, 1.0), m_time));
    }
}

//---------------------------------------------------------
//   Places, scrolling and zoom
//---------------------------------------------------------

void PianoRollView::setTime(double time)
{
    m_time = std::clamp(time, 0.0, endTime());
    emit scrollChanged();
    update();
}

double PianoRollView::endTime() const
{
    return std::max(m_notes.end, m_lines.empty() ? 0.0 : m_lines.back().time);
}

double PianoRollView::notesHeight() const
{
    return height() - std::clamp(height() * 0.25, 44.0, 110.0);
}

double PianoRollView::visibleTime() const
{
    return std::max(notesHeight(), 1.0) / m_scale;
}

double PianoRollView::yOf(double time) const
{
    return notesHeight() - (time - m_time) * m_scale;
}

qreal PianoRollView::scrollbarSize() const
{
    return visibleTime() / (endTime() + visibleTime());
}

//! The beginning of the piece is at the bottom
qreal PianoRollView::startScrollPosition() const
{
    return (endTime() - m_time) / (endTime() + visibleTime());
}

void PianoRollView::scroll(qreal position)
{
    if (!m_isPlaying) {
            setTime(endTime() - position * (endTime() + visibleTime()));
    }
}

void PianoRollView::zoom(qreal factor)
{
    m_scale = std::clamp(m_scale * factor, SLOWEST_FALL, FASTEST_FALL);
    setTime(m_time);
}

void PianoRollView::wheelEvent(QWheelEvent* event)
{
    QPointF delta = event->pixelDelta();
    if (delta.isNull()) {
        delta = QPointF(event->angleDelta()) * 0.5;
    }
    if (event->modifiers() & Qt::ControlModifier) {
        zoom(std::pow(1.005, delta.x() + delta.y()));
    } else if (!m_isPlaying) {
        setTime(m_time + delta.y() / m_scale);
    }
}

void PianoRollView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QuickPaintedView::geometryChange(newGeometry, oldGeometry);
    updateKeys();
    setTime(m_time);
}

void PianoRollView::updateKeys()
{
    int lowest = LOWEST_KEY;
    int highest = HIGHEST_KEY;
    for (const PianoRollNote& note : m_notes.notes) {
        lowest = std::min(lowest, note.pitch);
        highest = std::max(highest, note.pitch);
    }
    lowest -= isBlackKey(lowest) ? 1 : 0;
    highest += isBlackKey(highest) ? 1 : 0;

    int whiteKeys = 0;
    for (int pitch = lowest; pitch <= highest; ++pitch) {
        whiteKeys += isBlackKey(pitch) ? 0 : 1;
    }
    const double whiteWidth = width() / whiteKeys;
    const double blackWidth = whiteWidth * 0.6;

    m_lowestPitch = lowest;
    m_keys.clear();
    double left = 0.0;
    for (int pitch = lowest; pitch <= highest; ++pitch) {
        if (isBlackKey(pitch)) {
            m_keys.push_back({ left - blackWidth / 2.0, blackWidth, true });
        } else {
            m_keys.push_back({ left, whiteWidth, false });
            left += whiteWidth;
        }
    }
}

const PianoRollView::Key* PianoRollView::key(int pitch) const
{
    const int index = pitch - m_lowestPitch;
    return index >= 0 && index < int(m_keys.size()) ? &m_keys[index] : nullptr;
}

//---------------------------------------------------------
//   Painting
//---------------------------------------------------------

//! Navy for the upper staff and red for the lower one, in Caleb's colors. On a dark background navy is too dark.
QColor PianoRollView::handColor(bool isLowerStaff) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    if (isLowerStaff) {
        return theme.values[ACCENT_COLOR].value<QColor>();
    }
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    return isDark(ink) ? ink : BRIGHT_BLUE;
}

void PianoRollView::paint(QPainter* painter)
{
    painter->fillRect(boundingRect(), uiConfiguration()->currentTheme().values[BACKGROUND_SECONDARY_COLOR].value<QColor>());
    if (!score()) {
        return;
    }

    painter->save();
    painter->setClipRect(QRectF(0.0, 0.0, width(), notesHeight()));
    paintLines(painter);
    paintNotes(painter);
    painter->restore();
    paintKeys(painter);
}

void PianoRollView::paintLines(QPainter* painter) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor stroke = theme.values[STROKE_COLOR].value<QColor>();
    const QColor strong = isDark(ink) ? stroke : withOpacity(ink, 0.35); // the dark theme's strokes can't be seen here
    const QColor faint = isDark(ink) ? withOpacity(stroke, 0.45) : withOpacity(ink, 0.12);
    const double bottom = notesHeight();

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(QPen(faint, 1.0));
    for (size_t i = 0; i < m_keys.size(); ++i) {
        const int pitch = m_lowestPitch + int(i);
        if (pitch % 12 == 0 || pitch % 12 == 5) { // below C and F there is no black key
            painter->drawLine(QPointF(m_keys[i].left, 0.0), QPointF(m_keys[i].left, bottom));
        }
    }

    QFont font(QString::fromStdString(uiConfiguration()->fontFamily()));
    font.setPixelSize(uiConfiguration()->fontSize(FontSizeType::BODY));
    painter->setFont(font);
    painter->setRenderHint(QPainter::Antialiasing, true);

    const auto first = std::lower_bound(m_lines.begin(), m_lines.end(), m_time, [](const PianoRollLine& l, double time) {
        return l.time < time;
    });
    double previous = bottom + 100.0;
    for (auto it = first; it != m_lines.end(); ++it) {
        const double y = yOf(it->time);
        if (y < -40.0) {
            break;
        }
        const auto next = std::next(it);
        const bool hasRoom = next == m_lines.end() || (next->time - it->time) * m_scale >= 10.0;
        if (it->isMeasure || hasRoom) {
            painter->setPen(it->isMeasure ? QPen(strong, 1.5) : QPen(faint, 1.0));
            painter->drawLine(QPointF(0.0, y), QPointF(width(), y));
        }
        if (!it->label.isEmpty() && previous - y >= font.pixelSize() + 6.0) {
            painter->setPen(ink);
            painter->drawText(QPointF(6.0, y - 5.0), it->label);
            previous = y;
        }
    }
}

void PianoRollView::paintNotes(QPainter* painter) const
{
    const QColor paper = uiConfiguration()->currentTheme().values[BACKGROUND_SECONDARY_COLOR].value<QColor>();

    // On one key the shorter note is painted over the longer one, and the black keys over the white ones beside them
    std::vector<const PianoRollNote*> notes = m_notes.between(m_time, m_time + visibleTime());
    std::stable_sort(notes.begin(), notes.end(), [](const PianoRollNote* a, const PianoRollNote* b) {
        const bool isBlackA = isBlackKey(a->pitch);
        const bool isBlackB = isBlackKey(b->pitch);
        return isBlackA != isBlackB ? isBlackB : a->to - a->from > b->to - b->from;
    });

    painter->setRenderHint(QPainter::Antialiasing, true);
    for (const PianoRollNote* note : notes) {
        const Key* place = key(note->pitch);
        if (!place) {
            continue;
        }
        const double margin = place->isBlack ? 0.5 : 1.5;
        const double bottom = yOf(note->from) - 1.0;
        const double top = std::min(yOf(note->to) + 1.0, bottom - 2.0);
        const QRectF bar(place->left + margin, top, place->width - margin * 2.0, bottom - top);
        const double radius = std::min({ 3.0, bar.width() / 3.0, bar.height() / 2.0 });
        const QColor color = handColor(note->isLowerStaff);

        painter->setPen(Qt::NoPen);
        painter->setBrush(paper); // keeps it apart from the notes beside and below it
        painter->drawRoundedRect(bar.adjusted(-1.0, -1.0, 1.0, 1.0), radius + 1.0, radius + 1.0);
        if (m_selected.find(note->source) == m_selected.end()) {
            painter->setBrush(color);
            painter->drawRoundedRect(bar, radius, radius);
        } else {
            const double line = std::min(2.5, bar.width() / 4.0);
            painter->setBrush(withOpacity(color, 0.25));
            painter->setPen(QPen(color, line));
            painter->drawRoundedRect(bar.adjusted(line / 2.0, line / 2.0, -line / 2.0, -line / 2.0), radius, radius);
        }
    }
}

void PianoRollView::paintKeys(QPainter* painter) const
{
    const ThemeInfo& theme = uiConfiguration()->currentTheme();
    const QColor line = theme.values[STROKE_COLOR].value<QColor>();
    const QColor ink = theme.values[FONT_PRIMARY_COLOR].value<QColor>();
    const QColor blackKey = isDark(ink) ? ink : QColor(Qt::black);
    const double top = notesHeight();
    const double keyHeight = height() - top;

    // Of two notes on one key, the one that was struck last
    std::map<int, const PianoRollNote*> pressed;
    for (const PianoRollNote* note : m_notes.between(m_time, m_time + ROUNDING)) {
        if (note->release > m_time + ROUNDING) {
            pressed[note->pitch] = note;
        }
    }
    const auto pressedColor = [&](int pitch) {
        const auto it = pressed.find(pitch);
        return it != pressed.end() ? handColor(it->second->isLowerStaff) : QColor();
    };

    QFont font(QString::fromStdString(uiConfiguration()->fontFamily()));
    font.setPixelSize(9);
    painter->setFont(font);
    const QFontMetricsF metrics(font);

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->fillRect(QRectF(0.0, top, width(), keyHeight), WHITE_KEY);
    for (size_t i = 0; i < m_keys.size(); ++i) {
        const Key& place = m_keys[i];
        const int pitch = m_lowestPitch + int(i);
        if (place.isBlack) {
            continue;
        }
        const QColor color = pressedColor(pitch);
        if (color.isValid()) {
            painter->fillRect(QRectF(place.left, top, place.width, keyHeight), color);
        }
        painter->setPen(QPen(line, 1.0));
        painter->drawLine(QPointF(place.left, top), QPointF(place.left, height()));
        const QString name = QString("C%1").arg(pitch / 12 - 1);
        if (pitch % 12 == 0 && metrics.horizontalAdvance(name) + 2.0 < place.width) {
            painter->setPen(color.isValid() ? WHITE_KEY : QColor(Qt::black));
            painter->drawText(QRectF(place.left, height() - 15.0, place.width, 12.0), Qt::AlignCenter, name);
        }
    }

    for (size_t i = 0; i < m_keys.size(); ++i) {
        const Key& place = m_keys[i];
        if (!place.isBlack) {
            continue;
        }
        // The edge keeps it apart from a dark white key beside it
        QColor color = pressedColor(m_lowestPitch + int(i));
        if (color.isValid() && isDark(color) && !pressed[m_lowestPitch + int(i)]->isLowerStaff) {
            color = BRIGHT_BLUE;
        }
        const QRectF rect(place.left, top, place.width, keyHeight * 0.62);
        painter->fillRect(rect.adjusted(-1.0, 0.0, 1.0, 1.0), WHITE_KEY);
        painter->fillRect(rect, color.isValid() ? color : blackKey);
    }

    painter->setPen(QPen(isDark(ink) ? ink : line, 1.0));
    painter->drawLine(QPointF(0.0, top), QPointF(width(), top));
}
