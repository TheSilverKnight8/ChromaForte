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
#include "engraving/dom/part.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/segment.h"
#include "engraving/performance/editperformance.h"
#include "engraving/performance/performance.h"
#include "engraving/playback/playbackmodel.h"
#include "engraving/tests/utils/scorerw.h"

#include "mpe/internal/articulationprofilesrepository.h"

#include "notationscene/qml/MuseScore/NotationScene/pianoroll/pianorollnotes.h"

using namespace mu;
using namespace mu::engraving;
using namespace mu::notation;
using namespace muse;

namespace {
//! In sixteenths of a quarter note, which takes half a second here. MuseScore lets every note sound for 95 % of its
//! written length, so the ends are rounded down from that.
struct Played {
    int pitch = 0;
    int from = 0;
    int to = 0;
    bool isLowerStaff = false;

    bool operator==(const Played& o) const
    {
        return std::tie(pitch, from, to, isLowerStaff) == std::tie(o.pitch, o.from, o.to, o.isLowerStaff);
    }

    friend void PrintTo(const Played& p, std::ostream* out)
    {
        *out << p.pitch << " from " << p.from << " to " << p.to << (p.isLowerStaff ? " (lower)" : "");
    }
};
}

class NotationScene_PianoRollNotesTests : public ::testing::Test
{
public:
    void SetUp() override
    {
        m_score.reset(ScoreRW::readScore(u"data/pianoroll.mscx"));
        ASSERT_TRUE(m_score);
        m_model = std::make_unique<PlaybackModel>(modularity::globalCtx());
        m_model->profilesRepository.set(std::make_shared<mpe::ArticulationProfilesRepository>(modularity::globalCtx()));
        m_model->load(m_score.get());
    }

    void TearDown() override
    {
        m_model.reset();
        m_score.reset();
    }

    PianoRollNotes roll() const
    {
        const Part* part = m_score->parts().front();
        const mpe::PlaybackEventsMap events
            = m_model->resolveTrackPlaybackData(part->id(), part->instrumentId()).originEvents;
        return PianoRollNotes::fromPlayback(m_score.get(), { &events });
    }

    static std::vector<Played> played(const PianoRollNotes& roll, double from, double to)
    {
        std::vector<Played> result;
        for (const PianoRollNote& note : roll.notes) {
            if (note.from > from - 0.001 && note.from < to - 0.001) {
                result.push_back({ note.pitch, int(std::lround(note.from * 32.0)), int(std::floor(note.to * 32.0 + 0.01)),
                                   note.isLowerStaff });
            }
        }
        std::sort(result.begin(), result.end(), [](const Played& a, const Played& b) {
            return std::tie(a.from, a.pitch, a.to) < std::tie(b.from, b.pitch, b.to);
        });
        return result;
    }

    const Note* noteAt(int tick, int pitch) const
    {
        for (Segment* s = m_score->tick2segment(Fraction::fromTicks(tick), true, SegmentType::ChordRest); s; s = nullptr) {
            for (const EngravingItem* element : s->elist()) {
                for (const Note* note : element && element->isChord() ? toChord(element)->notes() : std::vector<Note*>()) {
                    if (note->ppitch() == pitch) {
                        return note;
                    }
                }
            }
        }
        return nullptr;
    }

    std::unique_ptr<MasterScore> m_score;
    std::unique_ptr<PlaybackModel> m_model;
};

//! A pickup measure, two notes of different lengths on one key, notes tied over a bar line, a triplet
TEST_F(NotationScene_PianoRollNotesTests, Notes_AsPlayed)
{
    const std::vector<Played> expected {
        { 48, 0, 76, true }, // tied
        { 67, 0, 15, false },
        { 55, 16, 76, true },
        { 76, 16, 23, false },
        { 76, 16, 46, false },
        { 71, 24, 31, false },
        { 69, 32, 47, false },
        { 74, 48, 93, false }, // tied
        { 48, 80, 85, true }, // triplet
        { 52, 85, 90, true },
        { 55, 91, 95, true },
    };
    EXPECT_EQ(played(roll(), 0.0, 2.95), expected);
}

//! The repeated measures are there twice, and the last one comes after them
TEST_F(NotationScene_PianoRollNotesTests, Repeats_AsPlayed)
{
    const PianoRollNotes notes = roll();
    std::vector<Played> first = played(notes, 1.5, 4.5); // from the second beat on, without the tie into the repeat
    std::vector<Played> second = played(notes, 5.5, 8.5);
    ASSERT_FALSE(first.empty());
    for (Played& note : first) {
        note.from += 128;
        note.to += 128;
    }
    EXPECT_EQ(first, second);

    const std::vector<Played> last {
        { 36, 272, 332, true },
        { 84, 272, 332, false }, // under the octave line
    };
    EXPECT_EQ(played(notes, 8.5, 100.0), last);
    EXPECT_NEAR(notes.end, 8.5 + 2.0 * 0.95, 0.001);
}

//! A key that is struck again right away goes up for a moment before, and one that isn't stays down until the end
TEST_F(NotationScene_PianoRollNotesTests, Keys_GoUpBetweenStrikes)
{
    mpe::PlaybackEventsMap events;
    const auto add = [&events](int pitch, int from, int duration) { // in milliseconds
        mpe::ArrangementContext arrangement;
        arrangement.nominalTimestamp = arrangement.actualTimestamp = from * 1000;
        arrangement.nominalDuration = arrangement.actualDuration = duration * 1000;
        mpe::PitchContext pitchContext;
        pitchContext.nominalPitchLevel = (pitch - mpe::ZERO_PITCH_LEVEL_MIDI_EQUIVALENT) * mpe::PITCH_LEVEL_STEP;
        events[from * 1000].push_back(mpe::NoteEvent(std::move(arrangement), std::move(pitchContext), mpe::ExpressionContext()));
    };
    add(60, 0, 500);
    add(60, 500, 100); // right after the one before
    add(60, 600, 1000);
    add(62, 0, 1000);
    add(62, 500, 100); // while the one before still sounds
    add(64, 0, 300);
    add(64, 0, 500); // at the same time
    add(64, 1000, 500); // later

    const auto release = [notes = PianoRollNotes::fromPlayback(m_score.get(), { &events }).notes](int pitch, double from, double to) {
        for (const PianoRollNote& note : notes) {
            if (note.pitch == pitch && std::abs(note.from - from) < 0.001 && std::abs(note.to - to) < 0.001) {
                return note.release;
            }
        }
        return -1.0;
    };
    EXPECT_NEAR(release(60, 0.0, 0.5), 0.44, 0.001);
    EXPECT_NEAR(release(60, 0.5, 0.6), 0.57, 0.001); // less for a fast one
    EXPECT_NEAR(release(60, 0.6, 1.6), 1.6, 0.001);
    EXPECT_NEAR(release(62, 0.0, 1.0), 0.44, 0.001);
    EXPECT_NEAR(release(62, 0.5, 0.6), 0.6, 0.001);
    EXPECT_NEAR(release(64, 0.0, 0.3), 0.3, 0.001);
    EXPECT_NEAR(release(64, 0.0, 0.5), 0.5, 0.001);
    EXPECT_NEAR(release(64, 1.0, 1.5), 1.5, 0.001);
}

//! Every sound knows its written note, in every repeat, and the time the playback goes to when it is selected
TEST_F(NotationScene_PianoRollNotesTests, Sounds_KnowTheirNotes)
{
    const PianoRollNotes notes = roll();
    for (const PianoRollNote& note : notes.notes) {
        EXPECT_TRUE(note.source);
    }

    const Note* written = noteAt(960, 69);
    ASSERT_TRUE(written);
    std::vector<double> times;
    for (const PianoRollNote& note : notes.notes) {
        if (note.source == written) {
            EXPECT_EQ(note.pitch, 69);
            times.push_back(note.chordTime);
        }
    }
    const RepeatList& repeats = m_score->repeatList();
    ASSERT_EQ(times.size(), 2);
    EXPECT_NEAR(times[0], repeats.utick2utime(960), 0.001);
    EXPECT_NEAR(times[1], repeats.utick2utime(960 + 3840), 0.001);
}

//! In the Performance tab the notes fall as they are changed there
TEST_F(NotationScene_PianoRollNotesTests, Performance_IsShownWhileItIsHeard)
{
    const Note* written = noteAt(960, 69);
    ASSERT_TRUE(written);
    if (!written->eid().isValid()) {
        written->assignNewEID();
    }

    NoteChange change;
    change.shift = 60; // an eighth of a quarter note later
    change.length = 0.5;
    PerformanceEdit edit;
    edit.notes.push_back({ { written->eid(), 1, 0 }, change });
    m_score->performance()->apply(edit);

    const std::vector<Played> plain { { 69, 32, 47, false } };
    const std::vector<Played> changed { { 69, 34, 41, false } };
    const auto it = [this]() {
        std::vector<Played> result = played(roll(), 0.9, 1.4);
        result.erase(std::remove_if(result.begin(), result.end(), [](const Played& p) { return p.pitch != 69; }), result.end());
        return result;
    };
    EXPECT_EQ(it(), plain);
    m_score->performance()->setActive(true);
    EXPECT_EQ(it(), changed);
    m_score->performance()->setActive(false);
    EXPECT_EQ(it(), plain);
}

TEST_F(NotationScene_PianoRollNotesTests, Between_FindsWhatIsThere)
{
    const PianoRollNotes notes = roll();
    for (double from = 0.0; from < notes.end; from += 0.37) {
        const double to = from + 0.9;
        size_t count = 0;
        for (const PianoRollNote& note : notes.notes) {
            count += note.from < to && note.to > from ? 1 : 0;
        }
        EXPECT_EQ(notes.between(from, to).size(), count);
    }
}

TEST_F(NotationScene_PianoRollNotesTests, Lines_InTheOrderOfPlaying)
{
    std::vector<std::pair<double, QString> > measures;
    double previous = -1.0;
    for (const PianoRollLine& line : pianoRollLines(m_score.get())) {
        EXPECT_GT(line.time, previous);
        previous = line.time;
        if (line.isMeasure) {
            measures.push_back({ line.time, line.label });
        }
    }
    ASSERT_EQ(measures.size(), 7);
    const std::vector<double> times { 0.0, 0.5, 2.5, 4.5, 6.5, 8.5, 10.5 };
    for (size_t i = 0; i < times.size(); ++i) {
        EXPECT_NEAR(measures[i].first, times[i], 0.001);
    }
    EXPECT_EQ(measures[0].second, QString()); // the pickup measure
    EXPECT_EQ(measures[1].second, QString("1"));
    EXPECT_EQ(measures[2].second, QString("2"));
    EXPECT_EQ(measures[5].second, QString("3"));
    EXPECT_EQ(measures[6].second, QString()); // the end
}

TEST_F(NotationScene_PianoRollNotesTests, NoScore_NoNotes)
{
    EXPECT_TRUE(PianoRollNotes::fromPlayback(nullptr, {}).notes.empty());
    EXPECT_TRUE(pianoRollLines(nullptr).empty());
}
