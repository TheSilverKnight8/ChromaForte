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

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <random>

#include "io/buffer.h"
#include "io/file.h"

#include "engraving/dom/breath.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/part.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/utils.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/infrastructure/mscwriter.h"
#include "engraving/performance/editperformance.h"
#include "engraving/performance/performance.h"
#include "engraving/playback/playbackmodel.h"
#include "engraving/rw/mscsaver.h"
#include "engraving/rw/rwregister.h"

#include "mpe/internal/articulationprofilesrepository.h"

#include "utils/scorerw.h"

using namespace mu::engraving;
using namespace muse;

static const String DATA_DIR(u"hiddenlayers_data/");
static constexpr int BAR = 4 * Constants::DIVISION;
static constexpr int BEAT = Constants::DIVISION;

namespace {
//! A note as it is played. Times are in microseconds; a quarter note takes 500000 of them.
struct Sound {
    int pitch = 0;
    int64_t start = 0;
    int64_t length = 0;
    int loudness = 0; // without the change
    int change = 0;
    bool operator==(const Sound& s) const
    {
        return std::tie(pitch, start, length, loudness, change) == std::tie(s.pitch, s.start, s.length, s.loudness, s.change);
    }

    friend void PrintTo(const Sound& s, std::ostream* out)
    {
        *out << "{" << s.pitch << " at " << s.start << " for " << s.length << ", loudness " << s.loudness << "+" << s.change << "}";
    }
};

using Sounds = std::vector<Sound>;
}

class Engraving_PerformanceTests : public ::testing::Test
{
public:
    void SetUp() override
    {
        MScore::hiddenLayers = true;
        score = ScoreRW::readScore(DATA_DIR + u"piano.mscx");
        ASSERT_TRUE(score);
    }

    void TearDown() override
    {
        delete score;
        MScore::hiddenLayers = false;
    }

    Performance* performance() const { return score->performance(); }

    void edit(const std::function<void()>& change) const
    {
        score->startCmd(TranslatableString::untranslatable("Performance tests"));
        change();
        score->endCmd();
    }

    //! Puts notes one after another in the first layer of a staff
    void write(const std::vector<std::pair<int, DurationType> >& notes, int tick = 0, staff_idx_t staff = 0) const
    {
        edit([&]() {
            Fraction at = Fraction::fromTicks(tick);
            for (const auto& [pitch, type] : notes) {
                Segment* segment = score->tick2measure(at)->undoGetSegment(SegmentType::ChordRest, at);
                score->expandVoice(segment, staff2track(staff));
                const Fraction duration = TDuration(type).fraction();
                score->setNoteRest(segment, staff2track(staff), pitch < 0 ? NoteVal() : NoteVal(pitch), duration);
                at += duration;
            }
        });
    }

    Note* noteAt(int tick, int pitch) const
    {
        for (const Segment* s = score->tick2segment(Fraction::fromTicks(tick), true, SegmentType::ChordRest);
             s && s->tick().ticks() == tick; s = s->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (s->element(track) && s->element(track)->isChord()) {
                    if (Note* note = toChord(s->element(track))->findNote(pitch)) {
                        return note;
                    }
                }
            }
        }
        return nullptr;
    }

    static EID eidOf(EngravingObject* object)
    {
        if (!object->eid().isValid()) {
            object->assignNewEID();
        }
        return object->eid();
    }

    void perform(PerformanceEdit change) const
    {
        edit([&]() { score->undo(new EditPerformance(performance(), std::move(change))); });
    }

    void change(Note* note, const NoteChange& noteChange, int pass = 1, int later = 0) const
    {
        ASSERT_TRUE(note);
        PerformanceEdit e;
        e.notes.push_back({ { eidOf(note), pass, later }, noteChange });
        perform(std::move(e));
    }

    TempoPoint point(int tick, double tempo, int pass = 1) const
    {
        Measure* measure = score->tick2measure(Fraction::fromTicks(tick));
        return { eidOf(measure), pass, tick - measure->tick().ticks(), tempo };
    }

    TempoPoint endPoint(double tempo) const
    {
        Measure* measure = score->lastMeasure();
        return { eidOf(measure), 1, measure->ticks().ticks(), tempo };
    }

    void setTempo(const TempoPoints& points) const
    {
        PerformanceEdit e;
        e.tempo = points;
        perform(std::move(e));
    }

    static Sounds play(PlaybackModel& model, Score* score)
    {
        if (!model.profilesRepository()) {
            model.profilesRepository.set(std::make_shared<mpe::ArticulationProfilesRepository>(modularity::globalCtx()));
            model.load(score);
        }
        const Part* part = score->parts().front();
        Sounds sounds;
        for (const auto& [time, events] : model.resolveTrackPlaybackData(part->id(), part->instrumentId()).originEvents) {
            for (const mpe::PlaybackEvent& event : events) {
                if (!std::holds_alternative<mpe::NoteEvent>(event)) {
                    continue;
                }
                const mpe::NoteEvent& note = std::get<mpe::NoteEvent>(event);
                static const int C4_LEVEL = notePitchLevel(Tpc::TPC_C, 4);
                Sound sound;
                sound.pitch = 60 + (note.pitchCtx().nominalPitchLevel - C4_LEVEL) / mpe::PITCH_LEVEL_STEP;
                sound.start = note.arrangementCtx().actualTimestamp;
                sound.length = note.arrangementCtx().actualDuration;
                sound.loudness = loudnessOf(note);
                sound.change = std::lround(note.expressionCtx().velocityChange * 127);
                sounds.push_back(sound);
            }
        }
        std::stable_sort(sounds.begin(), sounds.end(), [](const Sound& a, const Sound& b) {
            return std::tie(a.start, a.pitch) < std::tie(b.start, b.pitch);
        });
        return sounds;
    }

    Sounds play() const
    {
        PlaybackModel model(modularity::globalCtx());
        return play(model, score);
    }

    //! What the piano plays in the Score tab
    Sounds asWritten() const
    {
        const bool active = performance()->isActive();
        performance()->setActive(false);
        const Sounds sounds = play();
        performance()->setActive(active);
        return sounds;
    }

    //! In the Performance tab
    Sounds performed() const
    {
        const bool active = performance()->isActive();
        performance()->setActive(true);
        const Sounds sounds = play();
        performance()->setActive(active);
        return sounds;
    }

    ByteArray sheetMusic() const
    {
        io::Buffer buffer;
        buffer.open(io::IODevice::WriteOnly);
        EXPECT_TRUE(rw::RWRegister::writer(score->iocContext())->writeScore(score, &buffer));
        return buffer.data();
    }

    MasterScore* saveAndOpen(const String& name) const
    {
        const char* dir = std::getenv("CHROMAFORTE_TEST_OUTPUT");
        const String path = (dir ? String::fromUtf8(dir) + u"/" : String()) + name;
        io::File file(path);
        MscWriter::Params params;
        params.device = &file;
        params.filePath = path;
        params.mainFileName = u"performance.mscx";
        params.mode = MscIoMode::Zip;
        MscWriter writer(params);
        EXPECT_TRUE(writer.open());
        EXPECT_TRUE(MscSaver(score->iocContext()).writeMscz(score, writer, false));
        writer.close();
        EXPECT_FALSE(writer.hasError());
        return ScoreRW::readScore(path, true);
    }

    static constexpr DurationType Q = DurationType::V_QUARTER;
    static constexpr DurationType H = DurationType::V_HALF;
    static constexpr DurationType W = DurationType::V_WHOLE;
    static constexpr DurationType E = DurationType::V_EIGHTH;

    MasterScore* score = nullptr;
};

TEST_F(Engraving_PerformanceTests, emptyPerformancePlaysTheScore)
{
    write({ { 72, Q }, { 74, E }, { 76, E }, { 77, H } });
    write({ { 48, W } }, 0, 1);

    const Sounds written = asWritten();
    ASSERT_EQ(written.size(), 5u);
    EXPECT_EQ(performed(), written);
    EXPECT_TRUE(performance()->isEmpty());
}

TEST_F(Engraving_PerformanceTests, scoreTabKeepsPlayingTheScoreAsWritten)
{
    write({ { 72, Q }, { 74, Q }, { 76, Q }, { 77, Q } });
    const Sounds written = asWritten();
    const ByteArray music = sheetMusic();

    change(noteAt(BEAT, 74), { 60, 0.5, 20 });
    setTempo({ point(0, 0.5), point(BAR, 1.4) });

    EXPECT_NE(performed(), written);
    EXPECT_EQ(asWritten(), written);
    EXPECT_EQ(sheetMusic(), music);
}

TEST_F(Engraving_PerformanceTests, noteChanges)
{
    write({ { 72, Q }, { 74, Q }, { 76, Q }, { 77, Q } });
    edit([this]() { score->addNote(noteAt(BEAT, 74)->chord(), NoteVal(79)); }); // a chord of two
    const Sounds written = asWritten();
    ASSERT_EQ(written.size(), 5u);

    // A quarter of a beat later, half as long, louder. The other note of the chord stays.
    change(noteAt(BEAT, 74), { BEAT / 4, 0.5, 20 });
    // Earlier and longer, softer
    change(noteAt(2 * BEAT, 76), { -BEAT / 8, 1.5, -30 });
    // Before the start of the piece there is nothing
    change(noteAt(0, 72), { -BEAT, 1.0, 0 });

    Sounds expected = written;
    for (Sound& s : expected) {
        if (s.pitch == 74) {
            s = { 74, s.start + 125000, s.length / 2, s.loudness, 20 };
        } else if (s.pitch == 76) {
            s = { 76, s.start - 62500, s.length * 3 / 2, s.loudness, -30 };
        } else if (s.pitch == 72) {
            s.length = std::max<int64_t>(s.length - 500000, 1000);
        }
    }
    std::stable_sort(expected.begin(), expected.end(), [](const Sound& a, const Sound& b) {
        return std::tie(a.start, a.pitch) < std::tie(b.start, b.pitch);
    });
    const Sounds result = performed();
    ASSERT_EQ(result.size(), expected.size());
    for (size_t i = 0; i < result.size(); ++i) {
        EXPECT_EQ(result[i].pitch, expected[i].pitch);
        EXPECT_NEAR(result[i].start, expected[i].start, 1);
        EXPECT_NEAR(result[i].length, expected[i].length, 1);
        EXPECT_EQ(result[i].loudness, expected[i].loudness);
        EXPECT_EQ(result[i].change, expected[i].change);
    }
}

TEST_F(Engraving_PerformanceTests, sameTempoThroughout)
{
    write({ { 72, Q }, { 74, Q }, { 76, H } });
    const Sounds written = asWritten();
    setTempo({ point(0, 0.5), endPoint(0.5) });

    const Sounds half = performed();
    ASSERT_EQ(half.size(), written.size());
    for (size_t i = 0; i < half.size(); ++i) {
        EXPECT_NEAR(half[i].start, 2 * written[i].start, 2);
    }

    performance()->setActive(true);
    const RepeatList& repeats = score->repeatList();
    EXPECT_NEAR(repeats.utick2utime(score->endTick().ticks()), 2 * repeats.writtenTime(score->endTick().ticks()), 1e-6);
}

TEST_F(Engraving_PerformanceTests, tempoCurve)
{
    write({ { 72, W }, { 74, W }, { 76, W } });
    setTempo({ point(0, 0.8), point(BAR, 1.2), point(BAR + 2 * BEAT, 1.2), point(2 * BAR, 0.6) });
    performance()->setActive(true);

    const RepeatList& repeats = score->repeatList();
    const PerformanceTimeline& timeline = repeats.timeline();

    // It goes through the points, stays between them, and is smooth
    EXPECT_DOUBLE_EQ(timeline.tempoAt(0), 0.8);
    EXPECT_DOUBLE_EQ(timeline.tempoAt(BAR), 1.2);
    EXPECT_DOUBLE_EQ(timeline.tempoAt(2 * BAR), 0.6);
    EXPECT_DOUBLE_EQ(timeline.tempoAt(timeline.ticks()), 1.0); // where nothing is set it ends as written
    for (int tick = 0; tick < 2 * BAR; ++tick) {
        const double tempo = timeline.tempoAt(tick);
        EXPECT_LE(tempo, 1.2 + 1e-9);
        EXPECT_GE(tempo, 0.6 - 1e-9);
        EXPECT_LT(std::abs(timeline.tempoAt(tick + 1) - tempo), 0.002);
        if (tick > BAR && tick < BAR + 2 * BEAT) {
            EXPECT_NEAR(tempo, 1.2, 1e-9);
        }
    }

    // Time passes as the curve says: compared with a much finer sum
    const int end = timeline.ticks();
    double sum = 0.0;
    constexpr int PARTS = 20;
    int previousTick = -1;
    double previous = -1.0;
    for (int tick = 0; tick <= end; ++tick) {
        const double time = repeats.utick2utime(tick);
        EXPECT_NEAR(time, sum, 0.0005) << tick;
        EXPECT_GT(time, previous);
        previous = time;
        for (int i = 0; i < PARTS; ++i) {
            sum += 0.5 / BEAT / PARTS / timeline.tempoAt(tick + (i + 0.5) / PARTS); // 120 bpm
        }
        // The cursor follows the sound: back from the time to the same place
        const int back = repeats.utime2utick(time + 1e-7);
        EXPECT_EQ(back, tick);
        EXPECT_GE(back, previousTick);
        previousTick = back;
    }
}

TEST_F(Engraving_PerformanceTests, notesMoveWithTheTempo)
{
    write({ { 72, Q }, { 74, Q }, { 76, Q }, { 77, Q } });
    change(noteAt(2 * BEAT, 76), { BEAT / 2, 1.0, 0 });
    setTempo({ point(0, 0.5), endPoint(0.5) });
    const Sounds sounds = performed();
    ASSERT_EQ(sounds.size(), 4u);
    // Half a beat is twice as long at half the tempo
    EXPECT_NEAR(sounds[2].start, 2 * 1000000 + 500000, 2);
}

TEST_F(Engraving_PerformanceTests, repeatedMeasures)
{
    write({ { 72, W }, { 74, W }, { 76, W } });
    edit([this]() {
        score->firstMeasure()->undoChangeProperty(Pid::REPEAT_START, true);
        score->firstMeasure()->nextMeasure()->undoChangeProperty(Pid::REPEAT_END, true);
    });
    const Sounds written = asWritten();
    ASSERT_EQ(written.size(), 5u);

    change(noteAt(0, 72), { BEAT, 1.0, 10 }, 2);
    setTempo({ point(BAR, 0.5, 1), point(0, 1.0, 2) });

    const Sounds sounds = performed();
    ASSERT_EQ(sounds.size(), 5u);
    EXPECT_EQ(sounds[0].change, 0);
    EXPECT_EQ(sounds[2].pitch, 72);
    EXPECT_EQ(sounds[2].change, 10); // the second time only

    performance()->setActive(true);
    const RepeatList& repeats = score->repeatList();
    const PerformanceTimeline& timeline = repeats.timeline();
    ASSERT_GE(timeline.bars().size(), 5u);
    const std::vector<int> passes { 1, 1, 2, 2, 1 };
    for (size_t i = 0; i < passes.size(); ++i) {
        EXPECT_EQ(timeline.bars()[i].pass, passes[i]);
        EXPECT_EQ(timeline.bars()[i].utick, int(i) * BAR);
    }
    EXPECT_DOUBLE_EQ(timeline.tempoAt(BAR), 0.5);
    EXPECT_DOUBLE_EQ(timeline.tempoAt(3 * BAR), 1.0);
    const double secondTime = repeats.utick2utime(2 * BAR);
    EXPECT_NEAR(sounds[2].start / 1e6, secondTime + 0.5, 1e-5);
    EXPECT_NEAR(repeats.utick2utime(4 * BAR) - secondTime, 4.0, 1e-6); // the second time is as written

    // A repeat that is gone takes its second time with it; undo brings both back
    edit([this]() { score->firstMeasure()->nextMeasure()->undoChangeProperty(Pid::REPEAT_END, false); });
    for (const Sound& s : performed()) {
        EXPECT_EQ(s.change, 0);
    }
    score->undoRedo(true, nullptr);
    EXPECT_EQ(performed(), sounds);
}

TEST_F(Engraving_PerformanceTests, measureRepeatSign)
{
    write({ { 72, W } });
    edit([this]() {
        const Fraction tick = Fraction::fromTicks(BAR);
        score->cmdAddMeasureRepeat(score->tick2measure(tick), 1, 0);
    });
    const Sounds written = asWritten();
    ASSERT_EQ(written.size(), 2u);

    change(noteAt(0, 72), { 0, 1.0, 25 }, 1, 1);
    const Sounds sounds = performed();
    ASSERT_EQ(sounds.size(), 2u);
    EXPECT_EQ(sounds[0].change, 0);
    EXPECT_EQ(sounds[1].change, 25);
    ASSERT_EQ(performance()->performedNotes().size(), 0u); // only kept while it is active
}

TEST_F(Engraving_PerformanceTests, tiesOrnamentsAndPedal)
{
    write({ { 72, W }, { 74, H }, { 76, H } });
    edit([this]() {
        // A note over the bar line, a trill, and a pedal under all of it
        Note* first = noteAt(0, 72);
        score->setNoteRest(score->tick2segment(Fraction::fromTicks(BAR), true, SegmentType::ChordRest), 0, NoteVal(72), Fraction(1, 2));
        Tie* tie = Factory::createTie(score->dummy());
        tie->setStartNote(first);
        tie->setEndNote(noteAt(BAR, 72));
        tie->setTrack(first->track());
        tie->setTick(first->tick());
        tie->setTicks(first->chord()->ticks());
        score->undoAddElement(tie);

        Ornament* trill = Factory::createOrnament(score->dummy()->chord());
        trill->setSymId(SymId::ornamentTrill);
        trill->setTrack(0);
        trill->setParent(noteAt(BAR + 2 * BEAT, 76)->chord());
        score->undoAddElement(trill);
    });
    const Sounds written = asWritten();
    const auto others = [](const Sounds& all) {
        Sounds result;
        std::copy_if(all.begin(), all.end(), std::back_inserter(result), [](const Sound& s) { return s.pitch >= 76; });
        return result;
    };
    ASSERT_GT(others(written).size(), 4u);
    ASSERT_EQ(written.size() - others(written).size(), 1u);

    // The tied note is one note
    change(noteAt(0, 72), { BEAT, 0.5, 9 });
    Sounds sounds = performed();
    ASSERT_EQ(sounds.size(), written.size());
    EXPECT_EQ(sounds[0].change, 9);
    EXPECT_NEAR(sounds[0].start, 500000, 1);
    EXPECT_NEAR(sounds[0].length, written[0].length / 2, 1);
    EXPECT_EQ(others(sounds), others(written));

    // All notes of the trill move together, and it gets shorter as a whole
    change(noteAt(BAR + 2 * BEAT, 76), { BEAT / 2, 0.5, -7 });
    sounds = others(performed());
    const Sounds before = others(written);
    ASSERT_EQ(sounds.size(), before.size());
    for (size_t i = 0; i < sounds.size(); ++i) {
        EXPECT_NEAR(sounds[i].start, before[0].start + 250000 + (before[i].start - before[0].start) / 2, 2);
        EXPECT_NEAR(sounds[i].length, before[i].length / 2, 2);
        EXPECT_EQ(sounds[i].change, -7);
    }
}

TEST_F(Engraving_PerformanceTests, breathGetsLongerWithTheTempo)
{
    write({ { 72, H }, { 74, H } });
    edit([this]() {
        Segment* segment = score->firstMeasure()->undoGetSegment(SegmentType::Breath, Fraction(1, 2));
        Breath* breath = Factory::createBreath(segment);
        breath->setSymId(SymId::caesura);
        breath->setPause(1.0);
        breath->setTrack(0);
        breath->setParent(segment);
        score->undoAddElement(breath);
    });
    const Sounds written = asWritten();
    ASSERT_EQ(written.size(), 2u);
    ASSERT_NEAR(written[1].start, 2000000, 2);

    setTempo({ point(0, 0.5), endPoint(0.5) });
    const Sounds sounds = performed();
    EXPECT_NEAR(sounds[1].start, 4000000, 4);
    EXPECT_NEAR(sounds[0].length, 2 * written[0].length, 4);
}

TEST_F(Engraving_PerformanceTests, undoAndRedo)
{
    write({ { 72, Q }, { 74, Q }, { 76, H } });
    const Sounds written = asWritten();
    performance()->setActive(true);

    std::vector<Sounds> history { play() };
    EXPECT_EQ(history.front(), written);
    PlaybackModel live(modularity::globalCtx()); // as in the app
    play(live, score);
    const auto step = [&]() {
        EXPECT_EQ(play(live, score), play());
        history.push_back(play());
    };
    change(noteAt(BEAT, 74), { 30, 1.0, 0 });
    step();
    setTempo({ point(2 * BEAT, 0.7) });
    step();
    change(noteAt(BEAT, 74), { 30, 1.3, -12 });
    step();
    change(noteAt(BEAT, 74), {}); // back to as written
    step();
    EXPECT_TRUE(performance()->notes().empty());

    for (size_t i = history.size() - 1; i-- > 0;) {
        score->undoRedo(true, nullptr);
        EXPECT_EQ(play(live, score), history[i]) << i;
    }
    EXPECT_TRUE(performance()->isEmpty());
    for (size_t i = 1; i < history.size(); ++i) {
        score->undoRedo(false, nullptr);
        EXPECT_EQ(play(live, score), history[i]) << i;
    }
}

TEST_F(Engraving_PerformanceTests, saveAndOpen)
{
    write({ { 72, Q }, { 74, Q }, { 76, H }, { 77, W } });
    MasterScore* plain = saveAndOpen(u"performance-none.mscz");
    ASSERT_TRUE(plain);
    EXPECT_TRUE(plain->performance()->isEmpty());
    delete plain;

    edit([this]() {
        score->firstMeasure()->undoChangeProperty(Pid::REPEAT_START, true);
        score->firstMeasure()->nextMeasure()->undoChangeProperty(Pid::REPEAT_END, true);
    });
    change(noteAt(BEAT, 74), { -25, 1.25, 11 });
    change(noteAt(BEAT, 74), { 40, 1.0, 0 }, 2);
    change(noteAt(BAR, 77), { 0, 0.333, -90 });
    setTempo({ point(0, 0.91), point(BAR + 100, 1.3), point(2 * BEAT, 0.777, 2) });

    MasterScore* opened = saveAndOpen(u"performance.mscz");
    ASSERT_TRUE(opened);
    EXPECT_EQ(opened->performance()->notes(), performance()->notes());
    EXPECT_EQ(opened->performance()->tempo(), performance()->tempo());
    EXPECT_EQ(opened->performance()->toJson(), performance()->toJson());

    const Sounds here = performed();
    std::swap(score, opened);
    EXPECT_EQ(performed(), here);
    std::swap(score, opened);
    delete opened;
}

TEST_F(Engraving_PerformanceTests, damagedFile)
{
    write({ { 72, Q } });
    for (const char* json : { "", "{", "[]", "{}", "{\"version\":1,\"tempo\":3,\"notes\":\"x\"}",
                              "{\"version\":1,\"tempo\":[{\"measure\":\"?\",\"pass\":1,\"offset\":0,\"tempo\":0}],"
                              "\"notes\":[{\"note\":\"\",\"pass\":1,\"shift\":5},{\"pass\":\"a\"},7,{\"note\":\"1_1\",\"length\":[]}]}",
                              "{\"version\":\"x\",\"notes\":[{\"note\":5}]}" }) {
        performance()->read(ByteArray::fromRawData(json, std::strlen(json)));
        EXPECT_TRUE(performance()->isEmpty()) << json;
        EXPECT_EQ(performed(), asWritten());
    }
}

TEST_F(Engraving_PerformanceTests, changesStayWithTheirNotes)
{
    write({ { 72, Q }, { 74, Q }, { 76, Q }, { 77, Q }, { 79, W } });
    change(noteAt(BEAT, 74), { 0, 1.0, 1 });
    change(noteAt(3 * BEAT, 77), { 0, 1.0, 2 });
    change(noteAt(BAR, 79), { 0, 1.0, 3 });

    const auto expectAll = [this](const std::string& after) {
        std::map<int, int> found;
        for (const Sound& s : performed()) {
            if (s.change != 0) {
                found[s.pitch] = s.change;
            }
        }
        EXPECT_EQ(found, (std::map<int, int> { { 74, 1 }, { 77, 2 }, { 79, 3 } })) << after;
    };
    expectAll("nothing");

    const auto selectAnd = [this](int tick, int pitch, const std::function<void(Note*)>& what) {
        Note* note = noteAt(tick, pitch);
        ASSERT_TRUE(note);
        score->select(note);
        edit([&]() { what(note); });
    };
    selectAnd(0, 72, [this](Note* note) { score->changeCRlen(note->chord(), TDuration(H)); }); // longer, over the next note
    expectAll("longer note before it");
    selectAnd(BEAT, 74, [this](Note* note) { score->changeCRlen(note->chord(), TDuration(E)); });
    expectAll("shorter itself");
    selectAnd(3 * BEAT, 77, [this](Note* note) { score->changeCRlen(note->chord(), TDuration(H)); }); // over the bar line
    expectAll("over the bar line");
    selectAnd(2 * BEAT, 76, [this](Note* note) { score->deleteItem(note); });
    expectAll("deleting its neighbor");
    selectAnd(BAR, 79, [this](Note* note) { score->addNote(note->chord(), NoteVal(84)); });
    expectAll("a note added to its chord");
    edit([this]() { static_cast<Score*>(score)->insertMeasure(ElementType::MEASURE, score->firstMeasure()); });
    expectAll("a measure before it");

    // A deleted note is not heard, and has its change again when it is back
    selectAnd(2 * BAR, 79, [this](Note* note) { score->deleteItem(note); });
    for (const Sound& s : performed()) {
        EXPECT_NE(s.change, 3);
    }
    score->undoRedo(true, nullptr);
    expectAll("undo");
}

TEST_F(Engraving_PerformanceTests, performedNotes)
{
    write({ { 72, Q }, { -1, Q }, { 76, H }, { 77, W } });
    write({ { 48, W } }, BAR, 1);
    edit([this]() { score->firstMeasure()->undoChangeProperty(Pid::REPEAT_END, true); });
    change(noteAt(2 * BEAT, 76), { 10, 2.0, 5 }, 2);

    performance()->setActive(true);
    PlaybackModel live(modularity::globalCtx());
    play(live, score);
    const auto check = [this](size_t count) {
        const std::vector<PerformedNote>& notes = performance()->performedNotes();
        ASSERT_EQ(notes.size(), count);
        for (const PerformedNote& n : notes) {
            const bool changed = n.note->pitch() == 76 && n.pass == 2;
            EXPECT_EQ(n.change, changed ? (NoteChange { 10, 2.0, 5 }) : NoteChange()) << n.note->pitch();
            EXPECT_GT(n.duration, 0);
            EXPECT_GT(n.loudness, 30);
            EXPECT_LT(n.loudness, 127);
        }
    };
    check(6);
    write({ { 60, W } }, 2 * BAR);
    check(7); // the app's own model has played it again
    performance()->setActive(false);
    EXPECT_TRUE(performance()->performedNotes().empty());
}

TEST_F(Engraving_PerformanceTests, loudnessAsThePianoGetsIt)
{
    write({ { 72, Q }, { 74, Q } });
    const Sounds sounds = asWritten();
    EXPECT_EQ(sounds.front().loudness, 64); // without a dynamic, as in FluidSequencer::noteVelocity
}

TEST_F(Engraving_PerformanceTests, randomPerformances)
{
    std::mt19937 random(static_cast<unsigned int>(GTEST_FLAG_GET(random_seed)) + 6);
    const auto pick = [&random](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
    std::vector<std::pair<int, DurationType> > notes;
    for (int i = 0; i < 16; ++i) {
        notes.push_back({ 60 + i, pick(0, 1) ? Q : E });
    }
    write(notes);
    write({ { 40, W }, { 41, H }, { 42, H }, { 43, W } }, 0, 1);
    edit([this]() { score->firstMeasure()->nextMeasure()->undoChangeProperty(Pid::REPEAT_END, true); });

    const Sounds written = asWritten();
    performance()->setActive(true);
    PlaybackModel live(modularity::globalCtx());
    EXPECT_EQ(play(live, score), written);

    int undoable = 0;
    for (int i = 0; i < 120; ++i) {
        const std::vector<PerformedNote> performedNotes = performance()->performedNotes();
        const PerformedNote& n = performedNotes[pick(0, int(performedNotes.size()) - 1)];
        switch (pick(0, 3)) {
        case 0:
        case 1:
            change(const_cast<Note*>(n.note), { pick(-400, 400), pick(1, 40) / 10.0, pick(-80, 80) }, n.pass, n.later);
            ++undoable;
            break;
        case 2: {
            TempoPoints points = performance()->tempo();
            points.push_back(point(pick(0, 4 * BAR - 1), pick(40, 160) / 100.0, pick(1, 2)));
            setTempo(points);
            ++undoable;
            break;
        }
        case 3:
            if (undoable > 0) {
                score->undoRedo(true, nullptr);
                --undoable;
            }
            break;
        }
        const Sounds now = play(live, score);
        ASSERT_EQ(now, play()) << i;
        ASSERT_EQ(now.size(), written.size()) << i;

        const RepeatList& repeats = score->repeatList();
        double previous = -1.0;
        for (int tick = 0; tick <= repeats.timeline().ticks(); tick += 37) {
            const double time = repeats.utick2utime(tick);
            ASSERT_GT(time, previous) << i;
            ASSERT_EQ(repeats.utime2utick(time + 1e-7), tick) << i;
            previous = time;
        }
    }
    EXPECT_EQ(asWritten(), written);
}
