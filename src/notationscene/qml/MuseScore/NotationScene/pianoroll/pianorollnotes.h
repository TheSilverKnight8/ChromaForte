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

#include <unordered_map>
#include <vector>

namespace mu::engraving {
class Note;
class Score;
}

namespace mu::notation {
//! A bar of the piano roll: a note as it is written, together with the notes tied to it
struct PianoRollNote {
    int pitch = 0; // as it sounds
    int from = 0; // ticks
    int to = 0;
};

struct PianoRollNotes {
    std::vector<PianoRollNote> notes; // long ones first, so that a short one on the same key is painted over them
    std::unordered_map<const engraving::Note*, size_t> indexes; // every written note, also the tied ones

    static PianoRollNotes fromScore(const engraving::Score* score);
};
}
