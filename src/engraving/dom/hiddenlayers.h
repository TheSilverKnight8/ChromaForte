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
class Arpeggio;
class Beam;
class Chord;
class ChordRest;
class EngravingItem;
class InputState;
class MasterScore;
class Measure;
class Note;
class Score;
class Segment;
class Selection;
class Spanner;
class Tuplet;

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

//! Whether the app picks the layers on this staff. Drum and tablature staves work as in MuseScore.
bool appliesTo(const Score* score, staff_idx_t staffIdx, const Fraction& tick);

// --- Layout ---

//! The stem side a chord or beam gets from the notes sounding with it on its staff
Side side(const Chord* chord);
Side side(const Beam* beam);

//! The side for the number of a tuplet when its own notes do not decide it: it may have only rests, or tuplets inside of it
Side side(const Tuplet* tuplet);

//! Notes of one tuplet that overlap are in tuplets of the same kind in different layers. One number stands for all of
//! those on the same side. This gives them all: first the one that has the number.
std::vector<Tuplet*> tupletsWithOneNumber(Tuplet* tuplet);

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

//! Where a time is in the measure, also when nothing starts there yet
double tickX(const Measure* measure, const Fraction& tick);
Segment* segmentAtOrBefore(const Measure* measure, const Fraction& tick);

//! The chord of this length that starts here, or nullptr
Chord* chordOfLength(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks);

//! The chord that a new note of this length joins or replaces. A chord of the same written length, but not when a tuplet
//! has an empty place for the note here, where the length sounds shorter: so a new tuplet can be filled beside other notes.
Chord* chordForNewNote(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks);

//! Whether something can start at this time only in a tuplet
bool isTupletTick(const Measure* measure, const Fraction& tick);

//! The track a new note goes to, or nidx if all layers are taken
track_idx_t trackForNewNote(const Score* score, staff_idx_t staffIdx, const Fraction& tick, const Fraction& ticks);
//! The track a rest goes to that is entered in the middle of a tuplet, or nidx if nothing of a tuplet starts here
track_idx_t trackForNewTupletRest(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks);
//! Before a note is entered in the middle of a tuplet, in a layer without one: adds a tuplet of the same kind there. Undoable.
void addTupletForNewNote(Score* score, staff_idx_t staffIdx, const Fraction& tick, track_idx_t track);

//! Before a note is made longer: puts it in a layer where nothing is in its way, so that the notes it reaches stay.
//! False when all layers are taken.
bool makeRoomToLengthen(Chord* chord, const Fraction& ticks);

//! After a note in a tuplet was made shorter: when there is room for it in another tuplet of the same kind, and its own
//! has no other notes, it goes there, so that one tuplet is seen and not two. Undoable.
void joinTuplets(Chord* chord);

//! After a note in a tuplet was deleted: removes the tuplet if it is empty and beside another of the same kind. Undoable.
void removeSpareTuplet(Tuplet* tuplet);

//! Makes notes last until the next note on the staff. Returns the notes added after a barline or for a part of a chord.
std::vector<Note*> extendToNextNote(Chord* chord, const std::vector<Note*>& notes);

// --- Markings ---

//! The first and last chords of a range on this staff, whatever layers they are in: where a slur over the range goes
std::pair<Chord*, Chord*> outerChords(const Selection& range, staff_idx_t staffIdx);

//! The first or last note or rest that is seen in a measure on the staff of this one: for slurs that go on over a repeat
ChordRest* outerChordRest(const Measure* measure, const ChordRest* near, bool isLast);

//! After a change between these times: slurs whose last note is gone, and with it its place in the bar, end at the last
//! note or rest that is seen before it. Undoable.
void updateSlurs(Score* score, const Fraction& from, const Fraction& to);

//! In playback, an accent like sfz ends where the next note or rest starts in the bar. Not at gap rests or at places
//! that only a line or text is attached to: those are not saved. Otherwise the end of the bar.
const Segment* nextStart(const Segment* segment);

//! In playback, a line ends where another of its kind starts. That goes for lines of the same group only: lines on the
//! two staves do not end each other, and neither do the sustain and the sostenuto pedal.
size_t collisionGroup(const Spanner* spanner);

//! Where a line that is added to a staff goes. A trill line belongs to a note: the highest one that starts there.
track_idx_t trackForLine(const Spanner* line, const Segment* start, staff_idx_t staffIdx);

//! Whether a trill line is played on this chord: not on notes that are held while its first note is trilled
bool isTrilled(const Spanner* trill, const Chord* chord);

//! For an arpeggio that is about to be added: it covers all notes that start together on the staff. Undoable.
void spanWholeStaff(Arpeggio* arpeggio);

//! The arpeggio a chord is played with. With hidden layers this can be one that starts in another chord.
const Arpeggio* arpeggioOf(const Chord* chord);

//! The second chord for a two-note tremolo, put in the same layer as the first. Undoable. nullptr if there is none.
Chord* secondChordForTremolo(Chord* first);

//! Puts the input cursor at a time, also when nothing starts there yet
void setInputTick(InputState& is, const Score* score, const Fraction& tick);
//! Before something is entered: gives the place of the cursor a segment
void prepareInput(InputState& is);
//! The place the cursor goes to with the arrow keys: the same places as with the mouse. Negative when there is none.
Fraction nextInputTick(const InputState& is, const Score* score, bool forward);

// --- Moving through the score with the keyboard ---

//! What shows on the staff and starts here, whatever layer it is in: the one closest in pitch to where the user was
ChordRest* closest(const Segment* segment, staff_idx_t staffIdx, const ChordRest* from);
//! The same, or what is sounding there when this is a rest that does not show
ChordRest* shown(ChordRest* cr);
//! The next note up or down among everything that sounds at this time, going on to the next staff
EngravingItem* neighbour(EngravingItem* item, bool up);

// --- Rests ---

//! Makes the rests of one staff follow the rule: a rest shows only where no note is sounding. Undoable.
void updateRests(Measure* measure, staff_idx_t staffIdx);
//! After a file is read: the whole score, also when it was not made in Chromaforte. Not undoable.
void prepareAfterReading(MasterScore* score);
}
}
