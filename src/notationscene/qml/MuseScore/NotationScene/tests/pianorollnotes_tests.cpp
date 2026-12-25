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
#include <gtest/gtest.h>

#include <memory>
#include <tuple>

#include "engraving/dom/chord.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tie.h"
#include "engraving/tests/utils/scorerw.h"

#include "notationscene/qml/MuseScore/NotationScene/pianoroll/pianorollnotes.h"

using namespace mu;
using namespace mu::engraving;
using namespace mu::notation;

namespace mu::notation {
static bool operator<(const PianoRollNote& a, const PianoRollNote& b)
{
    return std::tie(a.from, a.pitch, a.to) < std::tie(b.from, b.pitch, b.to);
}

static bool operator==(const PianoRollNote& a, const PianoRollNote& b)
{
    return a.from == b.from && a.pitch == b.pitch && a.to == b.to;
}

static void PrintTo(const PianoRollNote& note, std::ostream* stream)
{
    *stream << note.pitch << " from " << note.from << " to " << note.to;
}
}

class NotationScene_PianoRollNotesTests : public ::testing::Test
{
public:
    void SetUp() override
    {
        m_score.reset(ScoreRW::readScore(u"data/pianoroll.mscx"));
        ASSERT_TRUE(m_score);
    }

    std::unique_ptr<MasterScore> m_score;
};

//! A pickup measure, two notes of different lengths on one key, notes tied over a barline, both kinds of grace notes, a triplet,
//! and a note under an octave line. The repeated measures are there once.
TEST_F(NotationScene_PianoRollNotesTests, Notes_AsWritten)
{
    std::vector<PianoRollNote> notes = PianoRollNotes::fromScore(m_score.get()).notes;
    std::sort(notes.begin(), notes.end());

    const std::vector<PianoRollNote> expected {
        { 48, 0, 2400 }, // tied
        { 67, 0, 480 },
        { 55, 480, 2400 },
        { 76, 480, 720 },
        { 76, 480, 1440 },
        { 71, 720, 960 },
        { 69, 960, 1440 },
        { 74, 1440, 2880 }, // tied
        { 48, 2400, 2560 }, // triplet
        { 52, 2560, 2720 },
        { 55, 2720, 2880 },
        { 76, 2880, 3360 },
        { 77, 2880, 2940 }, // acciaccatura
        { 77, 3360, 3840 },
        { 79, 3360, 3600 }, // appoggiatura
        { 72, 3840, 4320 },
        { 36, 4320, 6240 },
        { 84, 4320, 6240 }, // under the octave line
    };
    EXPECT_EQ(notes, expected);
}

TEST_F(NotationScene_PianoRollNotesTests, LongNotes_ComeFirst)
{
    const std::vector<PianoRollNote> notes = PianoRollNotes::fromScore(m_score.get()).notes;
    ASSERT_FALSE(notes.empty());
    for (size_t i = 1; i < notes.size(); ++i) {
        EXPECT_GE(notes[i - 1].to - notes[i - 1].from, notes[i].to - notes[i].from);
    }
}

//! A selected note is found by any of the notes tied together
TEST_F(NotationScene_PianoRollNotesTests, EveryWrittenNote_HasItsBar)
{
    const PianoRollNotes roll = PianoRollNotes::fromScore(m_score.get());

    size_t count = 0;
    const auto check = [&](const Note* note) {
        ++count;
        const auto it = roll.indexes.find(note);
        ASSERT_NE(it, roll.indexes.end());
        const PianoRollNote& bar = roll.notes.at(it->second);
        EXPECT_EQ(bar.pitch, note->ppitch());
        EXPECT_LE(bar.from, note->chord()->tick().ticks());
        if (!note->chord()->isGrace()) {
            EXPECT_GE(bar.to, note->chord()->endTick().ticks());
        }
        if (note->tieFor()) {
            EXPECT_EQ(roll.indexes.at(note->tieFor()->endNote()), it->second);
        }
    };
    for (const Segment* segment = m_score->firstSegment(SegmentType::ChordRest); segment;
         segment = segment->next1(SegmentType::ChordRest)) {
        for (const EngravingItem* element : segment->elist()) {
            if (!element || !element->isChord()) {
                continue;
            }
            for (const Note* note : toChord(element)->notes()) {
                check(note);
            }
            for (const Chord* grace : toChord(element)->graceNotes()) {
                for (const Note* note : grace->notes()) {
                    check(note);
                }
            }
        }
    }
    EXPECT_EQ(count, 20);
    EXPECT_EQ(roll.indexes.size(), count);
    EXPECT_EQ(roll.notes.size(), 18);
}

TEST_F(NotationScene_PianoRollNotesTests, NoScore_NoNotes)
{
    EXPECT_TRUE(PianoRollNotes::fromScore(nullptr).notes.empty());
}
