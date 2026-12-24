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

#include "../types/fraction.h"
#include "../types/types.h"

namespace mu::engraving {
class Beam;
class Chord;
class ChordRest;
class Measure;
class Score;

//! Hidden layers: the user never sees, picks or manages voices (SPEC.md, section 3).
//!
//! A staff still stores its notes in MuseScore's voices, called layers here, because one voice cannot hold
//! notes that overlap. The app picks the layer of every note itself, and nothing the user sees may depend on
//! which layer that was. The rules kept in every measure of every staff:
//!  - layer 0 is always complete: notes, visible rests where the staff is silent, and invisible gap rests
//!    where only other layers sound;
//!  - the other layers hold notes, and gap rests at most, so every visible rest is in layer 0.
//!    (Tuplets are the exception: a tuplet has to stay complete, so its rests stay in its own layer.)
//!
//! With MScore::hiddenLayers off, everything works as in MuseScore. MuseScore's own tests run that way.
namespace hiddenlayers {
enum class Side : unsigned char {
    NONE, // nothing else sounds with it: the usual stem direction applies
    UP,
    DOWN
};

bool enabled();

// --- Layout ---

//! The stem side a chord or beam gets from the notes sounding with it on its staff
Side side(const Chord* chord);
Side side(const Beam* beam);

//! Whether this belongs to the lower of the parts sounding together. Stands in for "is in voice 2 or 4".
bool isLower(const ChordRest* cr);

//! Whether chords of different layers sound at the same time anywhere in the given time
bool hasOverlap(const Measure* measure, staff_idx_t staffIdx, const Fraction& tick, const Fraction& ticks, bool considerInvisible);

//! The notes and rests of a staff in the order in which they can be beamed, across layers
std::vector<std::vector<ChordRest*> > beamStreams(const Measure* measure, staff_idx_t staffIdx);

// --- Note entry ---

//! Whether a note sounds on the staff at this tick
bool isSounding(const Measure* measure, staff_idx_t staffIdx, const Fraction& tick);

//! Where a note can be placed: rests and notes as in MuseScore, and every snap position while a note is sounding
std::vector<Fraction> inputTicks(const Measure* measure, staff_idx_t staffIdx, const Fraction& snap);

//! The track a new note goes to, or nidx if all layers are taken
track_idx_t trackForNewNote(const Score* score, staff_idx_t staffIdx, const Fraction& tick, const Fraction& ticks);

// --- Rests ---

//! Makes the rests of one staff follow the rule: a rest shows only where no note is sounding. Undoable.
void updateRests(Measure* measure, staff_idx_t staffIdx);
}
}
