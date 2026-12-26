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
#include "pianorollnotes.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/staff.h"
#include "engraving/performance/performance.h"

#include "translation.h"

using namespace mu::notation;
using namespace mu::engraving;
using namespace muse;

static constexpr double MICROSECONDS = 1000000.0;
static constexpr double RELEASE = 0.06; // seconds between two strikes of a key, at most
static constexpr double SAME_TIME = 0.01;

bool mu::notation::isBlackKey(int pitch)
{
    static constexpr bool IS_BLACK[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    return IS_BLACK[((pitch % 12) + 12) % 12];
}

static bool isLowerStaff(const MasterScore* score, staff_idx_t staffIdx)
{
    const Staff* staff = score->staff(staffIdx);
    return staff && staff->part() && staff->part()->staff(0) != staff;
}

PianoRollNotes PianoRollNotes::fromPlayback(const MasterScore* score, const std::vector<const mpe::PlaybackEventsMap*>& tracks)
{
    PianoRollNotes result;
    if (!score) {
        return result;
    }

    for (const mpe::PlaybackEventsMap* track : tracks) {
        for (const auto& [chordTime, events] : *track) {
            for (const mpe::PlaybackEvent& event : events) {
                const mpe::NoteEvent* played = std::get_if<mpe::NoteEvent>(&event);
                if (!played || !played->arrangementCtx().hasStart() || !played->arrangementCtx().hasEnd()) {
                    continue;
                }
                const mpe::ArrangementContext& arrangement = played->arrangementCtx();

                PianoRollNote note;
                note.pitch = int(std::lround(mpe::ZERO_PITCH_LEVEL_MIDI_EQUIVALENT
                                             + played->pitchCtx().nominalPitchLevel / double(mpe::PITCH_LEVEL_STEP)));
                note.from = arrangement.actualTimestamp / MICROSECONDS;
                note.to = note.from + arrangement.actualDuration / MICROSECONDS;
                note.release = note.to;
                note.chordTime = chordTime / MICROSECONDS;
                note.isLowerStaff = isLowerStaff(score, arrangement.staffLayerIndex);
                note.source = arrangement.source;
                result.notes.push_back(note);
                result.longest = std::max(result.longest, note.to - note.from);
                result.end = std::max(result.end, note.to);
            }
        }
    }

    std::stable_sort(result.notes.begin(), result.notes.end(), [](const PianoRollNote& a, const PianoRollNote& b) {
        return a.from < b.from;
    });

    std::unordered_map<int, double> nextStrikes;
    for (auto it = result.notes.rbegin(); it != result.notes.rend(); ++it) {
        const auto next = nextStrikes.find(it->pitch);
        if (next != nextStrikes.end() && next->second > it->from + SAME_TIME) {
            const double latest = next->second - std::min(RELEASE, (next->second - it->from) * 0.3);
            it->release = std::min(it->release, latest);
        }
        nextStrikes[it->pitch] = it->from;
    }
    return result;
}

std::vector<const PianoRollNote*> PianoRollNotes::between(double from, double to) const
{
    std::vector<const PianoRollNote*> result;
    const auto first = std::lower_bound(notes.begin(), notes.end(), from - longest, [](const PianoRollNote& note, double time) {
        return note.from < time;
    });
    for (auto it = first; it != notes.end() && it->from < to; ++it) {
        if (it->to > from) {
            result.push_back(&*it);
        }
    }
    return result;
}

std::vector<PianoRollLine> mu::notation::pianoRollLines(const MasterScore* score)
{
    std::vector<PianoRollLine> result;
    if (!score) {
        return result;
    }
    const RepeatList& repeats = score->repeatList();
    for (const PerformanceTimeline::Bar& bar : repeats.timeline().bars()) {
        QString label;
        if (!bar.measure->irregular()) { // a pickup measure has no number of its own, as in the sheet music
            label = QString::number(bar.measure->no() + 1);
            if (bar.pass > 1) {
                //: A measure that is played again: its number, and how many times it has been played by then
                label = qtrc("performance", "%1 (time %2)").arg(label).arg(bar.pass);
            }
        }
        const int beat = std::max(Fraction(1, std::max(bar.measure->timesig().denominator(), 1)).ticks(), 1);
        for (int tick = 0; tick < bar.ticks; tick += beat) {
            result.push_back({ repeats.utick2utime(bar.utick + tick), tick == 0, tick == 0 ? label : QString() });
        }
    }
    result.push_back({ repeats.utick2utime(repeats.timeline().ticks()), true, QString() });
    return result;
}
