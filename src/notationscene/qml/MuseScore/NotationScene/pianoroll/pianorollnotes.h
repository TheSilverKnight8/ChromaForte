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

#include <QString>

#include "mpe/events.h"

namespace mu::engraving {
class MasterScore;
}

namespace mu::notation {
bool isBlackKey(int pitch);

//! A key that is pressed in the piano roll, at the time it is heard. An ornament presses more than one for a written note.
struct PianoRollNote {
    int pitch = 0;
    double from = 0.0; // seconds
    double to = 0.0;
    double release = 0.0; // the key goes up a little before the end when it is struck again right away, so that both can be seen
    double chordTime = 0.0; // where the playback goes when the written note is selected
    bool isLowerStaff = false; // of its instrument
    const void* source = nullptr; // the written note, only to compare with
};

struct PianoRollLine {
    double time = 0.0;
    bool isMeasure = false; // or a beat
    QString label; // the bar number
};

struct PianoRollNotes {
    std::vector<PianoRollNote> notes; // by the time they start
    double longest = 0.0;
    double end = 0.0;

    //! Everything the instruments play, with the notes in the order of playing
    static PianoRollNotes fromPlayback(const engraving::MasterScore* score, const std::vector<const muse::mpe::PlaybackEventsMap*>& tracks);

    //! The notes that are there between two times
    std::vector<const PianoRollNote*> between(double from, double to) const;
};

//! Every bar line and beat, in the order of playing
std::vector<PianoRollLine> pianoRollLines(const engraving::MasterScore* score);
}
