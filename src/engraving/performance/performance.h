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

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "async/notification.h"
#include "global/types/bytearray.h"
#include "mpe/events.h"

#include "../infrastructure/eid.h"
#include "../types/types.h"

//! Chromaforte: the performance (SPEC 5): rubato, note timing, loudness and note length that are not written on the sheet music.
//! It is kept next to the score and never changes it. It is only heard while it is active.

namespace mu::engraving {
class Chord;
class MasterScore;
class Measure;
class Note;
class RepeatList;

//! One sounding of a note. A note sounds more than once in a repeat, and in a measure with a "repeat last measure" sign.
struct NoteSounding {
    EID note = EID::invalid();
    int pass = 1; // how many times the measure it sounds in has been played by then, this time included
    int later = 0; // with a measure repeat sign: how many measures after the note's own measure it sounds

    bool operator==(const NoteSounding& o) const { return note == o.note && pass == o.pass && later == o.later; }
};

struct NoteSoundingHash {
    size_t operator()(const NoteSounding& s) const { return std::hash<EID>()(s.note) ^ (size_t(s.pass) << 7) ^ (size_t(s.later) << 13); }
};

//! What is different from the way the score plays it
struct NoteChange {
    static constexpr double MIN_LENGTH = 0.05;
    static constexpr double MAX_LENGTH = 8.0;

    int shift = 0; // ticks; negative is earlier
    double length = 1.0; // of the length it has without the performance
    int loudness = 0; // MIDI velocity steps

    bool isNone() const { return shift == 0 && length == 1.0 && loudness == 0; }
    bool operator==(const NoteChange& o) const { return shift == o.shift && length == o.length && loudness == o.loudness; }
};

struct TempoPoint {
    static constexpr double MIN = 0.4;
    static constexpr double MAX = 1.6;

    EID measure = EID::invalid();
    int pass = 1;
    int offset = 0; // ticks from the start of the measure
    double tempo = 1.0; // of the written tempo

    bool operator==(const TempoPoint& o) const
    {
        return measure == o.measure && pass == o.pass && offset == o.offset && tempo == o.tempo;
    }
};

using NoteChanges = std::unordered_map<NoteSounding, NoteChange, NoteSoundingHash>;
using TempoPoints = std::vector<TempoPoint>;

struct PerformanceEdit {
    std::vector<std::pair<NoteSounding, NoteChange> > notes;
    std::optional<TempoPoints> tempo;
};

//! A note as the active performance plays it
struct PerformedNote {
    const Note* note = nullptr;
    int pass = 1;
    int later = 0;
    muse::mpe::timestamp_t start = 0; // microseconds; start, duration and loudness are without the change
    muse::mpe::duration_t duration = 0;
    int loudness = 0;
    NoteChange change;
    int utick = 0; // where it is written, in the order of playing
    double tickDuration = 0.0; // how long a tick takes there, in microseconds
};

//! The piece in the order it is played, and how the tempo curve stretches it
class PerformanceTimeline
{
public:
    struct Bar {
        const Measure* measure = nullptr;
        int utick = 0;
        int ticks = 0;
        int pass = 1;
    };

    struct Point {
        static constexpr int NOT_STORED = -1; // the curve starts and ends at the written tempo until something else is set there

        int utick = 0;
        double tempo = 1.0;
        int index = NOT_STORED; // in TempoPoints
    };

    PerformanceTimeline(const RepeatList& repeats, const TempoPoints& tempo);

    const std::vector<Bar>& bars() const { return m_bars; }
    const Bar* barAt(int utick) const;
    int ticks() const;

    const std::vector<Point>& points() const { return m_points; }
    double tempoAt(double utick) const;

    bool isAsWritten() const { return m_times.empty(); }
    double toPerformed(double writtenSecs) const;
    double toWritten(double performedSecs) const;

private:
    struct Time {
        double written = 0.0;
        double performed = 0.0;
    };

    void resolvePoints(const TempoPoints& tempo);
    void calculateTimes(const RepeatList& repeats);

    std::vector<Bar> m_bars;
    std::vector<Point> m_points;
    std::vector<double> m_slopes;
    std::vector<Time> m_times;
};

class Performance
{
public:
    explicit Performance(MasterScore* score)
        : m_score(score) {}

    Performance(const Performance&) = delete;
    Performance& operator=(const Performance&) = delete;

    //! While it is active, the score plays with the performance
    bool isActive() const { return m_active; }
    void setActive(bool active);

    bool isEmpty() const { return m_notes.empty() && m_tempo.empty(); }
    const NoteChanges& notes() const { return m_notes; }
    const TempoPoints& tempo() const { return m_tempo; }

    //! Makes the edit and turns it into the one that takes it back. The user's edits go through EditPerformance, so that they can be undone.
    void apply(PerformanceEdit& edit);

    //! Goes up with everything that changes the timing
    int revision() const { return m_revision; }
    muse::async::Notification changed() const { return m_changed; }

    //! Playback: puts the changes into what a chord plays. `sources` has the note of each event.
    void perform(const Chord* chord, int utick, const std::vector<const Note*>& sources, muse::mpe::PlaybackEventList& events);
    void clearPerformedNotes() { m_performedNotes.clear(); }
    const std::vector<PerformedNote>& performedNotes() const { return m_performedNotes; }

    void read(const muse::ByteArray& json);
    muse::ByteArray toJson() const;

private:
    MasterScore* m_score = nullptr;
    bool m_active = false;
    int m_revision = 0;
    NoteChanges m_notes;
    TempoPoints m_tempo;
    std::vector<PerformedNote> m_performedNotes;
    muse::async::Notification m_changed;
};

//! The loudness of a note from 1 to 127, as the piano gets it
int loudnessOf(const muse::mpe::NoteEvent& event);

//! Playback: the performance to play, or null to play the score as written
Performance* activePerformance(const Score* score);

//! Playback: the tempo at a place, with the tempo curve of the active performance
BeatsPerSecond playedTempo(const Score* score, int tick, int utick);
}
