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
#include <numeric>

#include "engraving/dom/chord.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tie.h"

using namespace mu::notation;
using namespace mu::engraving;

//! The tied note that goes on where this one ends. A tie into a repeated section ends somewhere else.
static const Note* continuation(const Note* note)
{
    const Tie* tie = note->tieFor();
    const Note* next = tie ? tie->endNote() : nullptr;
    if (!next || next == note || note->chord()->isGrace() || next->chord()->isGrace()) {
        return nullptr;
    }
    return next->chord()->tick() == note->chord()->endTick() ? next : nullptr;
}

static bool isContinuation(const Note* note)
{
    const Tie* tie = note->tieBack();
    const Note* previous = tie ? tie->startNote() : nullptr;
    return previous && continuation(previous) == note;
}

PianoRollNotes PianoRollNotes::fromScore(const Score* score)
{
    PianoRollNotes result;
    std::vector<std::vector<const Note*> > written; // the notes of each bar

    const auto add = [&](const Note* note, int from, int to) {
        result.notes.push_back({ note->ppitch(), from, to });
        written.push_back({ note });
    };

    // Grace notes have no time of their own in the score. As they are played: on the beat, or at the end of the note before.
    const auto addGraceNotes = [&](const GraceNotesGroup& graceNotes, const Chord* chord, bool isBefore) {
        if (graceNotes.empty()) {
            return;
        }
        const int count = int(graceNotes.size());
        const bool isShort = isBefore && (count > 1 || graceNotes.front()->noteType() == NoteType::ACCIACCATURA);
        int length = chord->actualTicks().ticks() / 2 / count;
        if (isShort) {
            length = std::min(length, Constants::DIVISION / 8);
        }
        for (const Chord* grace : graceNotes) {
            length = std::min(length, grace->ticks().ticks());
        }
        length = std::max(length, 1);
        int tick = isBefore ? chord->tick().ticks() : chord->endTick().ticks() - count * length;
        for (const Chord* grace : graceNotes) {
            for (const Note* note : grace->notes()) {
                add(note, tick, tick + length);
            }
            tick += length;
        }
    };

    for (const Measure* measure = score ? score->firstMeasure() : nullptr; measure; measure = measure->nextMeasure()) {
        for (const Segment* segment = measure->first(SegmentType::ChordRest); segment;
             segment = segment->next(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                const EngravingItem* element = segment->element(track);
                if (!element || !element->isChord() || element->staff()->isDrumStaff(segment->tick())) {
                    continue;
                }
                const Chord* chord = toChord(element);
                addGraceNotes(chord->graceNotesBefore(), chord, true);
                addGraceNotes(chord->graceNotesAfter(), chord, false);
                for (const Note* note : chord->notes()) {
                    if (isContinuation(note)) {
                        continue;
                    }
                    add(note, chord->tick().ticks(), chord->endTick().ticks());
                    for (const Note* next = continuation(note); next; next = continuation(next)) {
                        result.notes.back().to = next->chord()->endTick().ticks();
                        written.back().push_back(next);
                    }
                }
            }
        }
    }

    std::vector<size_t> order(result.notes.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const PianoRollNote& first = result.notes[a];
        const PianoRollNote& second = result.notes[b];
        return first.to - first.from > second.to - second.from;
    });
    std::vector<PianoRollNote> sorted;
    sorted.reserve(order.size());
    for (const size_t index : order) {
        for (const Note* note : written[index]) {
            result.indexes[note] = sorted.size();
        }
        sorted.push_back(result.notes[index]);
    }
    result.notes = std::move(sorted);
    return result;
}
