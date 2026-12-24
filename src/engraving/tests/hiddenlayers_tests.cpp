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
#include <random>
#include <set>

#include "engraving/dom/beam.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/hiddenlayers.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/undo.h"

#include "utils/scorerw.h"

using namespace mu::engraving;
using muse::PointF;

static const String DATA_DIR(u"hiddenlayers_data/");

static constexpr int C5 = 72;
static constexpr int G4 = 67;
static constexpr int F4 = 65;
static constexpr int E4 = 64;
static constexpr int C4 = 60;
static constexpr int C3 = 48;

namespace {
using Spans = std::vector<std::pair<Fraction, Fraction> >;

}

//! Everything here enters notes the way a user does: choose a length, click at a place. No test ever picks a voice.
class Engraving_HiddenLayersTests : public ::testing::Test
{
public:
    void SetUp() override
    {
        MScore::hiddenLayers = true;
        score = ScoreRW::readScore(DATA_DIR + u"piano.mscx");
        ASSERT_TRUE(score);
        score->inputState().setNoteEntryMode(true);
    }

    void TearDown() override
    {
        delete score;
        MScore::hiddenLayers = false;
    }

    Measure* measureAt(const Fraction& tick) const { return score->tick2measure(tick); }

    //! The point on the page for a time and pitch, between the segments when nothing starts there
    PointF pointFor(const Fraction& tick, int pitch, staff_idx_t staffIdx) const
    {
        const Measure* m = measureAt(tick);
        const Segment* before = nullptr;
        const Segment* after = nullptr;
        for (const Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
            if (s->tick() <= tick) {
                before = s;
            } else if (!after) {
                after = s;
            }
        }
        const double endX = after ? after->x() : m->ldata()->bbox().width();
        const Fraction endTick = after ? after->tick() : m->endTick();
        const double part = (tick - before->tick()).toDouble() / (endTick - before->tick()).toDouble();
        const double x = before->x() + (endX - before->x()) * part;

        const int line = relStep(absStep(pitch), score->staff(staffIdx)->clef(tick));
        const double y = m->system()->staff(staffIdx)->bbox().y() + line * 0.5 * score->style().spatium();
        return PointF(x, y) + m->canvasPos();
    }

    muse::Ret click(const Fraction& tick, int pitch, const TDuration& duration, staff_idx_t staffIdx = 0)
    {
        score->inputState().setDuration(duration);
        // The app keeps the cursor on the staff that is clicked
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        const muse::Ret ret = score->putNote(pointFor(tick, pitch, staffIdx), false, false);
        score->endCmd();
        return ret;
    }

    static TDuration dotted(DurationType type)
    {
        TDuration d(type);
        d.setDots(1);
        return d;
    }

    Note* noteAt(const Fraction& tick, int pitch, staff_idx_t staffIdx = 0) const
    {
        const Segment* s = measureAt(tick)->findSegment(SegmentType::ChordRest, tick);
        for (track_idx_t track = staff2track(staffIdx); s && track < staff2track(staffIdx + 1); ++track) {
            if (s->element(track) && s->element(track)->isChord()) {
                if (Note* note = toChord(s->element(track))->findNote(pitch)) {
                    return note;
                }
            }
        }
        return nullptr;
    }

    Spans shownRests(const Measure* m, staff_idx_t staffIdx = 0) const
    {
        Spans rests;
        for (const Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
            for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
                const EngravingItem* e = s->element(track);
                if (e && e->isRest() && !toRest(e)->isGap()) {
                    rests.push_back({ s->rtick(), toRest(e)->actualTicks() });
                }
            }
        }
        return rests;
    }

    void remove(EngravingItem* item)
    {
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->deleteItem(item);
        score->endCmd();
    }

    void tieFrom(Note* note)
    {
        score->select(note);
        score->inputState().setNoteEntryMode(false);
        score->cmdToggleTie();
        score->inputState().setNoteEntryMode(true);
    }

    void join(const std::vector<Note*>& notes)
    {
        score->deselectAll();
        for (Note* note : notes) {
            score->select(note, SelectType::ADD);
        }
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->cmdSetBeamMode(BeamMode::MID);
        score->endCmd();
    }

    //! The rest rule, checked tick by tick from scratch: a rest shows exactly where nothing sounds on the staff.
    void checkRestRule() const
    {
        for (const Measure* m = score->firstMeasure(); m; m = m->nextMeasure()) {
            for (staff_idx_t staffIdx = 0; staffIdx < score->nstaves(); ++staffIdx) {
                const int unit = 30; // a 64th
                const int count = m->ticks().ticks() / unit;
                std::vector<int> notes(count, 0);
                std::vector<int> rests(count, 0);
                std::vector<int> layer0(count, 0);
                for (const Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
                    for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
                        const ChordRest* cr = s->cr(track);
                        if (!cr) {
                            continue;
                        }
                        const int from = s->rtick().ticks() / unit;
                        const int to = from + cr->actualTicks().ticks() / unit;
                        ASSERT_LE(to, count);
                        for (int i = from; i < to; ++i) {
                            notes[i] += cr->isChord();
                            rests[i] += cr->isRest() && !toRest(cr)->isGap();
                            layer0[i] += track2voice(track) == 0;
                        }
                    }
                }
                for (int i = 0; i < count; ++i) {
                    ASSERT_EQ(rests[i], notes[i] ? 0 : 1) << "measure " << m->no() << " staff " << staffIdx << " tick " << i * unit;
                    ASSERT_EQ(layer0[i], 1) << "measure " << m->no() << " staff " << staffIdx << " tick " << i * unit;
                }
            }
        }
    }

    //! All notes, rests, ties and beams as the user sees them, without layers
    std::vector<std::string> seen(const Score* s) const
    {
        std::vector<std::string> result;
        for (const Measure* m = s->firstMeasure(); m; m = m->nextMeasure()) {
            for (const Segment* seg = m->first(SegmentType::ChordRest); seg; seg = seg->next(SegmentType::ChordRest)) {
                for (track_idx_t track = 0; track < s->ntracks(); ++track) {
                    const ChordRest* cr = seg->cr(track);
                    if (!cr || (cr->isRest() && toRest(cr)->isGap())) {
                        continue;
                    }
                    std::string text = std::to_string(seg->tick().ticks()) + " staff " + std::to_string(track2staff(track))
                                       + " length " + cr->ticks().toString().toStdString();
                    if (cr->beam()) {
                        text += " beam of " + std::to_string(cr->beam()->elements().size()) + " from "
                                + std::to_string(cr->beam()->elements().front()->tick().ticks());
                    }
                    if (cr->isRest()) {
                        result.push_back(text + " rest");
                        continue;
                    }
                    text += toChord(cr)->up() ? " up" : " down";
                    for (const Note* note : toChord(cr)->notes()) {
                        result.push_back(text + " pitch " + std::to_string(note->pitch()) + (note->tieFor() ? " tied" : ""));
                    }
                }
            }
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    static std::string noteText(const Fraction& tick, staff_idx_t staffIdx, const Fraction& length, int pitch)
    {
        return std::to_string(tick.ticks()) + " staff " + std::to_string(staffIdx) + " length "
               + length.reduced().toString().toStdString() + " pitch " + std::to_string(pitch);
    }

    //! Every note: where, how long, which pitch
    std::multiset<std::string> notes() const
    {
        std::multiset<std::string> result;
        for (const Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (!s->element(track) || !s->element(track)->isChord()) {
                    continue;
                }
                for (const Note* note : toChord(s->element(track))->notes()) {
                    result.insert(noteText(s->tick(), track2staff(track), note->chord()->ticks(), note->pitch()));
                }
            }
        }
        return result;
    }

    //! Saves, opens and compares. Set CHROMAFORTE_TEST_OUTPUT to keep the files.
    void checkSaveAndOpen(const String& name) const
    {
        const char* dir = std::getenv("CHROMAFORTE_TEST_OUTPUT");
        const String path = (dir ? String::fromUtf8(dir) + u"/" : String()) + name + u".mscx";
        ASSERT_TRUE(ScoreRW::saveScore(score, path));
        MasterScore* opened = ScoreRW::readScore(path, true);
        ASSERT_TRUE(opened);
        const std::vector<std::string> before = seen(score);
        const std::vector<std::string> after = seen(opened);
        EXPECT_EQ(before.size(), after.size());
        for (size_t i = 0; i < std::min(before.size(), after.size()); ++i) {
            EXPECT_EQ(before[i], after[i]);
        }
        delete opened;
    }

    MasterScore* score = nullptr;
};

// SPEC.md section 7, first check: an eighth note placed under a quarter note without choosing a voice
TEST_F(Engraving_HiddenLayersTests, eighthUnderQuarter)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);

    Note* quarter = noteAt(Fraction(0, 1), C5);
    Note* eighth = noteAt(Fraction(0, 1), E4);
    ASSERT_TRUE(quarter && eighth);
    EXPECT_EQ(quarter->chord()->ticks(), Fraction(1, 4));
    EXPECT_EQ(eighth->chord()->ticks(), Fraction(1, 8));
    // Section 3.4: opposite stems
    EXPECT_TRUE(quarter->chord()->up());
    EXPECT_FALSE(eighth->chord()->up());
    // Section 3.2: no rest after the eighth, because the quarter is still sounding
    for (const auto& rest : shownRests(score->firstMeasure())) {
        EXPECT_GE(rest.first, Fraction(1, 4));
    }
    checkRestRule();
    checkSaveAndOpen(u"1-eighth-under-quarter");
}

TEST_F(Engraving_HiddenLayersTests, orderOfEntryDoesNotMatter)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    click(Fraction(1, 1), E4, DurationType::V_EIGHTH);
    click(Fraction(1, 1), C5, DurationType::V_QUARTER);

    for (const Fraction& tick : { Fraction(0, 1), Fraction(1, 1) }) {
        ASSERT_TRUE(noteAt(tick, C5) && noteAt(tick, E4));
        EXPECT_TRUE(noteAt(tick, C5)->chord()->up());
        EXPECT_FALSE(noteAt(tick, E4)->chord()->up());
    }
    EXPECT_EQ(shownRests(measureAt(Fraction(0, 1))).front().first, Fraction(1, 4));
    EXPECT_EQ(shownRests(measureAt(Fraction(1, 1))).front().first, Fraction(1, 4));
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, sameLengthMakesAChord)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    click(Fraction(0, 1), G4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C4, DurationType::V_EIGHTH);

    EXPECT_EQ(noteAt(Fraction(0, 1), C5)->chord(), noteAt(Fraction(0, 1), G4)->chord());
    EXPECT_EQ(noteAt(Fraction(0, 1), E4)->chord(), noteAt(Fraction(0, 1), C4)->chord());
    checkRestRule();
}

// Second check: correct rests
TEST_F(Engraving_HiddenLayersTests, restsShowOnlyInSilence)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(1, 4), E4, DurationType::V_EIGHTH);
    click(Fraction(1, 2), G4, DurationType::V_QUARTER);
    checkRestRule();
    EXPECT_EQ(shownRests(score->firstMeasure()), (Spans { { Fraction(3, 4), Fraction(1, 4) } }));
    // Judged separately for each staff
    EXPECT_EQ(shownRests(score->firstMeasure(), 1), (Spans { { Fraction(0, 1), Fraction(1, 1) } }));

    checkSaveAndOpen(u"2a-rests");

    // With the half note gone, the silence around the eighth shows
    remove(noteAt(Fraction(0, 1), C5));
    checkRestRule();
    EXPECT_EQ(shownRests(score->firstMeasure()).front(), std::make_pair(Fraction(0, 1), Fraction(1, 4)));
    checkSaveAndOpen(u"2b-rests-after-deleting");

    score->undoRedo(true, nullptr);
    checkRestRule();
    EXPECT_EQ(shownRests(score->firstMeasure()), (Spans { { Fraction(3, 4), Fraction(1, 4) } }));
    score->undoRedo(false, nullptr);
    checkRestRule();
}

// Third check: a note entered partway through a held note
TEST_F(Engraving_HiddenLayersTests, notePartwayThroughHeldNote)
{
    click(Fraction(0, 1), C5, DurationType::V_WHOLE);
    ASSERT_FALSE(score->firstMeasure()->findSegment(SegmentType::ChordRest, Fraction(3, 8))); // nothing there to click on
    click(Fraction(3, 8), E4, DurationType::V_QUARTER);

    Note* note = noteAt(Fraction(3, 8), E4);
    ASSERT_TRUE(note);
    EXPECT_EQ(note->chord()->ticks(), Fraction(1, 4));
    EXPECT_EQ(noteAt(Fraction(0, 1), C5)->chord()->ticks(), Fraction(1, 1));
    EXPECT_TRUE(shownRests(score->firstMeasure()).empty());
    checkRestRule();
    checkSaveAndOpen(u"3-partway");
}

// Sections 3.3: the positions the mouse can reach
TEST_F(Engraving_HiddenLayersTests, snapping)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);

    auto reachable = [this]() {
        std::vector<Fraction> ticks;
        const Measure* m = score->firstMeasure();
        const double y = pointFor(Fraction(0, 1), E4, 0).y();
        for (double x = 0; x < m->ldata()->bbox().width(); x += 0.5) {
            Position p;
            if (!score->getPosition(&p, PointF(m->canvasPos().x() + x, y), 0)) {
                continue;
            }
            const Fraction tick = p.tick.negative() ? p.segment->tick() : p.tick;
            if (ticks.empty() || ticks.back() != tick) {
                ticks.push_back(tick);
            }
        }
        return ticks;
    };
    using Ticks = std::vector<Fraction>;

    // Eighths at first. The rest after the half note is one half rest, so it gives one position.
    score->inputState().setDuration(DurationType::V_QUARTER);
    EXPECT_EQ(reachable(), (Ticks { { 0, 1 }, { 1, 8 }, { 1, 4 }, { 3, 8 }, { 1, 2 } }));

    // A shorter note makes it finer, dots or not
    score->inputState().setDuration(DurationType::V_16TH);
    EXPECT_EQ(reachable().size(), 9u);
    score->inputState().setDuration(dotted(DurationType::V_16TH));
    EXPECT_EQ(reachable().size(), 9u);

    // The spacing is a setting of its own
    score->inputState().setDuration(DurationType::V_QUARTER);
    score->inputState().setSnapDuration(DurationType::V_QUARTER);
    EXPECT_EQ(reachable(), (Ticks { { 0, 1 }, { 1, 4 }, { 1, 2 } }));
}

// Fourth check: a tie and a beam between notes that would have been in different voices
TEST_F(Engraving_HiddenLayersTests, tieAcrossLayers)
{
    click(Fraction(0, 1), C5, dotted(DurationType::V_QUARTER));
    click(Fraction(1, 8), E4, DurationType::V_QUARTER);
    click(Fraction(3, 8), E4, DurationType::V_EIGHTH);

    Note* first = noteAt(Fraction(1, 8), E4);
    Note* second = noteAt(Fraction(3, 8), E4);
    ASSERT_TRUE(first && second);
    ASSERT_NE(first->track(), second->track()); // or this would test nothing

    tieFrom(first);
    ASSERT_TRUE(first->tieFor());
    EXPECT_EQ(first->tieFor()->endNote(), second);
    EXPECT_EQ(second->tieBack(), first->tieFor());
    checkRestRule();
    checkSaveAndOpen(u"4-tie");
}

TEST_F(Engraving_HiddenLayersTests, beamAcrossLayers)
{
    // Follows by itself, as it would in one voice
    click(Fraction(0, 1), C5, dotted(DurationType::V_QUARTER));
    click(Fraction(1, 4), E4, DurationType::V_EIGHTH);
    click(Fraction(3, 8), F4, DurationType::V_EIGHTH);

    const Chord* first = noteAt(Fraction(1, 4), E4)->chord();
    const Chord* second = noteAt(Fraction(3, 8), F4)->chord();
    ASSERT_NE(first->track(), second->track());
    ASSERT_TRUE(first->beam());
    EXPECT_EQ(first->beam(), second->beam());
    EXPECT_EQ(first->up(), second->up());
    checkSaveAndOpen(u"5-beam");
}

TEST_F(Engraving_HiddenLayersTests, beamJoinedByHandOverOverlappingNotes)
{
    // The second note starts while the first is still sounding, which one voice cannot hold at all
    click(Fraction(0, 1), E4, dotted(DurationType::V_EIGHTH));
    click(Fraction(1, 8), G4, DurationType::V_EIGHTH);
    Note* first = noteAt(Fraction(0, 1), E4);
    Note* second = noteAt(Fraction(1, 8), G4);
    ASSERT_TRUE(first && second);
    EXPECT_NE(first->track(), second->track());
    EXPECT_FALSE(first->chord()->beam());

    join({ first, second });
    ASSERT_TRUE(first->chord()->beam());
    EXPECT_EQ(first->chord()->beam(), second->chord()->beam());
    checkRestRule();
    checkSaveAndOpen(u"6-beam-by-hand");

    score->undoRedo(true, nullptr);
    EXPECT_FALSE(first->chord()->beam());
    score->undoRedo(false, nullptr);
    EXPECT_TRUE(first->chord()->beam());
}

// Section 3.4
TEST_F(Engraving_HiddenLayersTests, stemsCanBeFlippedByHand)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    Chord* quarter = noteAt(Fraction(0, 1), C5)->chord();
    Chord* eighth = noteAt(Fraction(0, 1), E4)->chord();

    score->select(quarter->upNote());
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->cmdFlip();
    score->endCmd();
    EXPECT_FALSE(quarter->up());
    EXPECT_TRUE(eighth->up()); // the other one makes room
}

TEST_F(Engraving_HiddenLayersTests, stemsOppositeWithBeams)
{
    // A half note over four eighths, and the other way around
    for (int measure : { 0, 1 }) {
        const Fraction start(measure, 1);
        click(start, measure ? C4 : C5, DurationType::V_HALF);
        for (int i = 0; i < 4; ++i) {
            click(start + Fraction(i, 8), measure ? C5 : E4, DurationType::V_EIGHTH);
        }
        const Chord* half = noteAt(start, measure ? C4 : C5)->chord();
        const Chord* eighth = noteAt(start, measure ? C5 : E4)->chord();
        ASSERT_TRUE(eighth->beam());
        EXPECT_EQ(eighth->beam()->elements().size(), 4u);
        EXPECT_NE(half->up(), eighth->up());
        EXPECT_EQ(half->up(), measure == 0);
    }
    checkRestRule();
    checkSaveAndOpen(u"7-stems-with-beams");
}

TEST_F(Engraving_HiddenLayersTests, notesOverTheBarline)
{
    click(Fraction(0, 1), G4, dotted(DurationType::V_HALF));
    click(Fraction(3, 4), C5, DurationType::V_HALF);
    click(Fraction(7, 8), E4, DurationType::V_QUARTER);
    ASSERT_TRUE(noteAt(Fraction(3, 4), C5)->tieFor());
    ASSERT_TRUE(noteAt(Fraction(7, 8), E4)->tieFor());
    checkRestRule();
    checkSaveAndOpen(u"8-over-the-barline");
}

TEST_F(Engraving_HiddenLayersTests, moreThanFourLayers)
{
    // Eight notes that all start at different times and are all held: MuseScore's four voices cannot hold this
    static const std::vector<int> pitches { 60, 62, 64, 65, 67, 69, 71, 72 };
    for (int i = 0; i < 8; ++i) {
        const Fraction tick(i, 8);
        const std::vector<TDuration> lengths = toDurationList(Fraction(1, 1) - tick, true);
        click(tick, pitches[i], lengths.front());
    }
    std::set<track_idx_t> tracks;
    for (int i = 0; i < 8; ++i) {
        ASSERT_TRUE(noteAt(Fraction(i, 8), pitches[i]));
        tracks.insert(noteAt(Fraction(i, 8), pitches[i])->track());
    }
    EXPECT_GT(tracks.size(), 4u);
    checkRestRule();
    checkSaveAndOpen(u"9-many-layers");
}

TEST_F(Engraving_HiddenLayersTests, fullStaffRefusesTheNote)
{
    // One note in every layer: all start together, and all have different lengths
    std::set<Fraction> lengths;
    for (DurationType type : { DurationType::V_WHOLE, DurationType::V_HALF, DurationType::V_QUARTER, DurationType::V_EIGHTH,
                               DurationType::V_16TH, DurationType::V_32ND, DurationType::V_64TH }) {
        for (int dots = 0; dots < 3 && lengths.size() < VOICES; ++dots) {
            TDuration d(type);
            d.setDots(dots);
            if (d.fraction() <= Fraction(1, 1) && lengths.insert(d.fraction()).second) {
                EXPECT_TRUE(click(Fraction(0, 1), C4 + int(lengths.size()), d));
            }
        }
    }
    ASSERT_EQ(lengths.size(), VOICES);
    checkRestRule();

    const std::vector<std::string> before = seen(score);
    EXPECT_FALSE(click(Fraction(0, 1), C3, DurationType::V_128TH));
    EXPECT_EQ(seen(score), before);
}

TEST_F(Engraving_HiddenLayersTests, trackNumbersInFiles)
{
    // As in MuseScore, with four voices for each staff
    EXPECT_EQ(trackToFile(int(staff2track(1, 0))), 4);
    EXPECT_EQ(trackToFile(int(staff2track(2, 3))), 11);
    EXPECT_EQ(trackFromFile(4), int(staff2track(1, 0)));
    for (int track = -2; track < 100 * int(VOICES); ++track) {
        EXPECT_EQ(trackFromFile(trackToFile(track)), track);
    }
}

TEST_F(Engraving_HiddenLayersTests, randomEditing)
{
    // Hundreds of random clicks and deletions. After each one, the rest rule has to hold.
    // Other random numbers: --gtest_random_seed=N
    std::mt19937 random(static_cast<unsigned int>(::testing::UnitTest::GetInstance()->random_seed()));
    auto pick = [&random](int count) { return int(random() % count); };
    const std::vector<TDuration> lengths {
        DurationType::V_HALF, dotted(DurationType::V_QUARTER), DurationType::V_QUARTER, dotted(DurationType::V_EIGHTH),
        DurationType::V_EIGHTH, DurationType::V_16TH
    };
    const std::vector<int> pitches { C4, 62, E4, F4, G4, 69, 71, C5 };
    const std::vector<std::string> blank = seen(score);

    int changes = 0;
    for (int i = 0; i < 400; ++i) {
        const TDuration length = lengths[pick(int(lengths.size()))];
        const Fraction tick(pick(48), 16);
        const staff_idx_t staffIdx = pick(2);
        const std::multiset<std::string> notesBefore = notes();
        bool removing = pick(3) == 0;
        if (removing) {
            std::vector<Note*> all;
            for (const Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
                for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                    if (s->element(track) && s->element(track)->isChord()) {
                        all.push_back(toChord(s->element(track))->upNote());
                    }
                }
            }
            if (all.empty()) {
                continue;
            }
            remove(all[pick(int(all.size()))]);
        } else {
            const int pitch = pitches[pick(int(pitches.size()))] - (staffIdx ? 12 : 0);
            // As in MuseScore, a click on a note that is already there takes it out of its chord.
            // When it is the only note, nothing changes.
            Position p;
            score->inputState().setDuration(length);
            ASSERT_TRUE(score->getPosition(&p, pointFor(tick, pitch, staffIdx), 0));
            const Fraction at = p.tick.negative() ? p.segment->tick() : p.tick;
            const track_idx_t track = hiddenlayers::trackForNewNote(score, staffIdx, at, length.fraction());
            const EngravingItem* there = track == muse::nidx ? nullptr : p.segment->element(track);
            if (there && there->isChord() && there->tick() == at) {
                removing = toChord(there)->findNote(pitch) && toChord(there)->notes().size() > 1;
            }
            click(tick, pitch, length, staffIdx);
        }
        ++changes;
        checkRestRule();
        ASSERT_FALSE(HasFatalFailure()) << "after change " << i;
        // No other note is lost or changed
        const std::multiset<std::string> notesAfter = notes();
        if (removing) {
            ASSERT_EQ(notesAfter.size() + 1, notesBefore.size()) << "after change " << i;
            ASSERT_TRUE(std::includes(notesBefore.begin(), notesBefore.end(), notesAfter.begin(), notesAfter.end())) << "after change " << i;
        } else {
            ASSERT_TRUE(std::includes(notesAfter.begin(), notesAfter.end(), notesBefore.begin(), notesBefore.end())) << "after change " << i;
        }
        // The cursor never points at something that is gone
        const Segment* cursor = score->inputState().segment();
        ASSERT_TRUE(!cursor || score->tick2segment(cursor->tick(), false, SegmentType::ChordRest) == cursor);
    }
    checkSaveAndOpen(u"10-random");

    const std::vector<std::string> full = seen(score);
    int undone = 0;
    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
        ++undone;
    }
    EXPECT_LE(undone, changes);
    EXPECT_EQ(seen(score), blank);
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
    }
    EXPECT_EQ(seen(score), full);
}
