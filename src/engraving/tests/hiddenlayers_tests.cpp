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
#include <map>
#include <random>
#include <set>

#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/breath.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/fermata.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/hiddenlayers.h"
#include "engraving/dom/line.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/ottava.h"
#include "engraving/dom/part.h"
#include "engraving/dom/pedal.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/playtechannotation.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/system.h"
#include "engraving/dom/text.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/trill.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/undo.h"
#include "engraving/compat/midi/compatmidirender.h"
#include "engraving/playback/playbackcontext.h"
#include "engraving/playback/playbackmodel.h"
#include "engraving/types/symnames.h"

#include "mpe/internal/articulationprofilesrepository.h"

#include "utils/scorerw.h"

using namespace mu::engraving;
using muse::PointF;

static const String DATA_DIR(u"hiddenlayers_data/");

static constexpr int A4 = 69;
static constexpr int B4 = 71;
static constexpr int C5 = 72;
static constexpr int G4 = 67;
static constexpr int F4 = 65;
static constexpr int E4 = 64;
static constexpr int C4 = 60;
static constexpr int C3 = 48;

namespace {
using Spans = std::vector<std::pair<Fraction, Fraction> >;

//! A note as it is played. Times are in milliseconds; a quarter note takes 500 of them.
struct Sound {
    int start = 0;
    int pitch = 0;
    int length = 0;
    int level = 0; // as asked by the dynamics
    int loudest = 0; // with accents and the like
    int end() const { return start + length; }
    bool operator==(const Sound& s) const
    {
        return std::tie(start, pitch, length, level, loudest) == std::tie(s.start, s.pitch, s.length, s.level, s.loudest);
    }
    friend void PrintTo(const Sound& s, std::ostream* out)
    {
        *out << "{" << s.pitch << " at " << s.start << " for " << s.length << ", level " << s.level << "/" << s.loudest << "}";
    }
};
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

    // --- With the keyboard ---

    void cursorTo(const Fraction& tick, staff_idx_t staffIdx = 0)
    {
        score->deselectAll();
        score->inputState().setTrack(staff2track(staffIdx));
        hiddenlayers::setInputTick(score->inputState(), score, tick);
    }

    Fraction cursor() const { return score->inputState().tick(); }

    //! A letter key. The pitch has to be a white key.
    void type(int pitch, const TDuration& duration)
    {
        score->inputState().setDuration(duration);
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->cmdAddPitch(absStep(pitch), false, false);
        score->endCmd();
    }

    void typeRest(const TDuration& duration)
    {
        score->inputState().setDuration(duration);
        score->cmdEnterRest(duration);
    }

    //! Ctrl+3 and its like
    void typeTuplet(const Fraction& ratio, const TDuration& duration)
    {
        InputState& is = score->inputState();
        is.setDuration(duration);
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->prepareTupletInput();
        score->expandVoice();
        if (is.cr()) {
            score->changeCRlen(is.cr(), duration);
            score->addTuplet(is.cr(), ratio, TupletNumberType::SHOW_NUMBER, TupletBracketType::AUTO_BRACKET);
        }
        score->endCmd();
    }

    //! Presses an arrow key again and again: all the places it goes to
    std::vector<Fraction> places(const String& key, int count)
    {
        std::vector<Fraction> result;
        for (int i = 0; i < count; ++i) {
            const EngravingItem* item = score->move(key);
            result.push_back(score->noteEntryMode() || !item ? cursor() : item->tick());
        }
        return result;
    }

    //! Two voices as MuseScore would have written them, rests included
    void setAsInMuseScore(track_idx_t track, const std::vector<std::pair<int, TDuration> >& notes, const Fraction& start = Fraction(0, 1))
    {
        MScore::hiddenLayers = false;
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        Fraction tick = start;
        for (const auto& [pitch, duration] : notes) {
            Segment* segment = score->tick2measure(tick)->undoGetSegment(SegmentType::ChordRest, tick);
            score->expandVoice(segment, track);
            score->setNoteRest(segment, track, NoteVal(pitch), duration.fraction());
            tick += duration.fraction();
        }
        score->endCmd();
        MScore::hiddenLayers = true;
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

    //! A length button with the note selected
    void setLength(Note* note, const TDuration& duration)
    {
        ASSERT_TRUE(note);
        score->select(note);
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->changeCRlen(note->chord(), duration);
        score->endCmd();
    }

    void remove(EngravingItem* item)
    {
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->deleteItem(item);
        score->endCmd();
    }

    //! Drops something from a palette on a note
    EngravingItem* drop(EngravingItem* item, Note* note)
    {
        EditData data(nullptr);
        data.dropElement = item;
        item->setParent(nullptr);
        item->setTrack(note->track());
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        EngravingItem* dropped = note->drop(data);
        if (dropped && dropped->hasVoiceAssignmentProperties()) {
            dropped->setInitialTrackAndVoiceAssignment(note->track(), false);
        }
        score->endCmd();
        return dropped;
    }

    Dynamic* addDynamic(DynamicType type, Note* note)
    {
        Dynamic* dynamic = Factory::createDynamic(score->dummy()->segment());
        dynamic->setDynamicType(type);
        dynamic->setXmlText(Dynamic::dynamicText(type));
        return toDynamic(drop(dynamic, note));
    }

    void selectRange(const Fraction& from, const Fraction& to, staff_idx_t staffStart, staff_idx_t staffEnd)
    {
        score->deselectAll();
        score->selection().setRange(score->tick2segment(from, true, SegmentType::ChordRest), score->tick2segment(to, true),
                                    staffStart, staffEnd);
        score->selection().updateSelectedElements();
    }

    template<class T>
    T* addLine(T* line, const Fraction& from, const Fraction& to, staff_idx_t staffIdx = 0)
    {
        line->setTrack(staff2track(staffIdx));
        line->setTrack2(staff2track(staffIdx));
        line->setTick(from);
        line->setTick2(to);
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->undoAddElement(line);
        score->endCmd();
        return line;
    }

    //! Without the notes that only go on from one before them
    size_t struckNotes() const
    {
        size_t count = 0;
        for (const Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (s->cr(track) && s->cr(track)->isChord()) {
                    const std::vector<Note*>& all = toChord(s->cr(track))->notes();
                    count += std::count_if(all.begin(), all.end(), [](const Note* note) { return !note->tieBack(); });
                }
            }
        }
        return count;
    }

    static bool isInScore(const Note* note)
    {
        const Chord* chord = note->chord();
        return chord && muse::contains(chord->notes(), const_cast<Note*>(note)) && chord->segment()->element(chord->track()) == chord;
    }

    //! Every tie joins two notes that both know about it, and the second starts where the first is over
    void checkTies() const
    {
        for (const Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (!s->cr(track) || !s->cr(track)->isChord()) {
                    continue;
                }
                for (const Note* note : toChord(s->cr(track))->notes()) {
                    const std::string where = noteText(note->tick(), track2staff(track), note->chord()->ticks(), note->pitch());
                    if (const Tie* tie = note->tieBack()) {
                        EXPECT_EQ(tie->endNote(), note) << where;
                        EXPECT_TRUE(tie->startNote() && tie->startNote()->tieFor() == tie && isInScore(tie->startNote())) << where;
                    }
                    if (const Tie* tie = note->tieFor()) {
                        EXPECT_EQ(tie->startNote(), note) << where;
                        EXPECT_TRUE(tie->endNote() && tie->endNote()->tieBack() == tie && isInScore(tie->endNote())) << where;
                        if (tie->endNote()) {
                            EXPECT_EQ(tie->endNote()->tick(), note->chord()->endTick()) << where;
                            EXPECT_EQ(tie->endNote()->pitch(), note->pitch()) << where;
                        }
                    }
                }
            }
        }
    }

    //! Every slur starts and ends at a note or rest that is there and is seen
    void checkSlurs() const
    {
        for (const auto& pair : score->spannerMap().map()) {
            Spanner* slur = pair.second;
            if (!slur->isSlur()) {
                continue;
            }
            const Segment* first = score->tick2segment(slur->tick(), true, SegmentType::ChordRest);
            const Segment* last = score->tick2segment(slur->tick2(), true, SegmentType::ChordRest);
            ASSERT_TRUE(first && last);
            EXPECT_EQ(slur->startElement(), first->element(slur->track()));
            EXPECT_EQ(slur->endElement(), last->element(slur->effectiveTrack2()));
            for (const EngravingItem* e : { slur->startElement(), slur->endElement() }) {
                EXPECT_TRUE(e && !(e->isRest() && toRest(e)->isGap()));
            }
        }
    }

    //! What the piano plays, in order, with the app's own rules for articulations
    std::vector<Sound> play() const
    {
        PlaybackModel model(muse::modularity::globalCtx());
        return play(model);
    }

    //! With a model that is loaded already: as the app does while the score is edited
    std::vector<Sound> play(PlaybackModel& model) const { return play(model, score); }

    static std::vector<Sound> play(PlaybackModel& model, Score* score)
    {
        if (!model.profilesRepository()) {
            model.profilesRepository.set(std::make_shared<muse::mpe::ArticulationProfilesRepository>(muse::modularity::globalCtx()));
            model.load(score);
        }
        const Part* part = score->parts().front();
        std::vector<Sound> sounds;
        for (const auto& [time, events] : model.resolveTrackPlaybackData(part->id(), part->instrumentId()).originEvents) {
            for (const muse::mpe::PlaybackEvent& event : events) {
                if (!std::holds_alternative<muse::mpe::NoteEvent>(event)) {
                    continue;
                }
                const muse::mpe::NoteEvent& note = std::get<muse::mpe::NoteEvent>(event);
                static const int C4_LEVEL = notePitchLevel(Tpc::TPC_C, 4);
                Sound sound;
                sound.start = int(note.arrangementCtx().actualTimestamp / 1000);
                sound.length = int(note.arrangementCtx().actualDuration / 1000);
                sound.pitch = C4 + (note.pitchCtx().nominalPitchLevel - C4_LEVEL) / muse::mpe::PITCH_LEVEL_STEP;
                sound.level = note.expressionCtx().nominalDynamicLevel;
                sound.loudest = note.expressionCtx().expressionCurve.maxAmplitudeLevel();
                sounds.push_back(sound);
            }
        }
        std::stable_sort(sounds.begin(), sounds.end(), [](const Sound& a, const Sound& b) {
            return std::tie(a.start, a.pitch) < std::tie(b.start, b.pitch);
        });
        return sounds;
    }

    //! What sounds in only one of the two, empty when they are the same
    static std::string difference(const std::vector<Sound>& a, const std::vector<Sound>& b)
    {
        std::multiset<std::string> onlyA;
        for (const Sound& sound : a) {
            onlyA.insert(::testing::PrintToString(sound));
        }
        std::string onlyB;
        for (const Sound& sound : b) {
            auto it = onlyA.find(::testing::PrintToString(sound));
            if (it == onlyA.end()) {
                onlyB += "\n  + " + ::testing::PrintToString(sound);
            } else {
                onlyA.erase(it);
            }
        }
        std::string result;
        for (const std::string& sound : onlyA) {
            result += "\n  - " + sound;
        }
        return result + onlyB;
    }

    //! The first time this pitch sounds, or the first from a time on
    static Sound soundOf(const std::vector<Sound>& sounds, int pitch, int from = 0)
    {
        for (const Sound& s : sounds) {
            if (s.pitch == pitch && s.start >= from) {
                return s;
            }
        }
        ADD_FAILURE() << "pitch " << pitch << " does not sound";
        return Sound();
    }

    Arpeggio* addArpeggio(Note* note, ArpeggioType type = ArpeggioType::NORMAL)
    {
        Arpeggio* arpeggio = Factory::createArpeggio(score->dummy()->chord());
        arpeggio->setArpeggioType(type);
        drop(arpeggio, note);
        return note->chord()->arpeggio() ? note->chord()->arpeggio() : note->chord()->spanArpeggio();
    }

    void moveArpeggioEnd(Arpeggio* arpeggio, Grip grip, AnchorRebaseDirection direction)
    {
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        if (grip == Grip::START) {
            arpeggio->rebaseStartAnchor(direction);
        } else {
            arpeggio->rebaseEndAnchor(direction);
        }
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
                const int unit = 10; // fits 64ths and triplets
                const int count = m->ticks().ticks() / unit;
                std::vector<int> notes(count, 0);
                std::vector<int> rests(count, 0);
                std::vector<int> layer0(count, 0);
                // Rests of tuplets cannot be split outside of the tuplet: they hide when a note sounds in any part of them
                std::vector<int> hidden(count, 0);
                for (const Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
                    for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                        const ChordRest* cr = s->cr(track);
                        if (cr && track2staff(track) != staffIdx && cr->isChord() && cr->vStaffIdx() == staffIdx) {
                            // A chord moved here from the other staff sounds here too
                            for (int i = s->rtick().ticks() / unit; i < (cr->endTick() - m->tick()).ticks() / unit; ++i) {
                                notes[i] += 1;
                            }
                        }
                        if (!cr || track2staff(track) != staffIdx) {
                            continue;
                        }
                        // In the middle of each unit, which is far from any rounding
                        const int from = (s->rtick().ticks() + unit / 2) / unit;
                        const int to = ((cr->endTick() - m->tick()).ticks() + unit / 2) / unit;
                        ASSERT_LE(to, count);
                        for (int i = from; i < to; ++i) {
                            notes[i] += cr->isChord();
                            rests[i] += cr->isRest() && !toRest(cr)->isGap();
                            layer0[i] += track2voice(track) == 0;
                            hidden[i] += cr->isRest() && cr->tuplet() && toRest(cr)->isGap();
                        }
                    }
                }
                for (int i = 0; i < count; ++i) {
                    ASSERT_EQ(rests[i], notes[i] ? 0 : hidden[i] ? std::min(rests[i], 1) : 1) << "measure " << m->no() << " staff " << staffIdx << " tick " << i * unit;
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
    std::multiset<std::string> notes() const { return notes(score); }

    static std::multiset<std::string> notes(const Score* score)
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
    //! The way the app opens a file, see EngravingProject::setupMasterScore
    static MasterScore* open(const String& path)
    {
        MasterScore* opened = ScoreRW::readScore(path, true);
        if (opened) {
            hiddenlayers::prepareAfterReading(opened);
            opened->setLayoutAll();
            opened->update();
        }
        return opened;
    }

    //! Whether a note or tuplet of this layer sounds between these times
    bool isTaken(track_idx_t track, const Fraction& from, const Fraction& to) const
    {
        for (const Segment* s = score->firstSegment(SegmentType::ChordRest); s && s->tick() < to; s = s->next1(SegmentType::ChordRest)) {
            const ChordRest* cr = s->cr(track);
            if (cr && (cr->isChord() || cr->tuplet()) && cr->endTick() > from) {
                return true;
            }
        }
        return false;
    }

    //! The tuplets with a number to be seen
    static std::vector<const Tuplet*> shownNumbers(const Score* s)
    {
        std::vector<const Tuplet*> result;
        for (const Segment* seg = s->firstSegment(SegmentType::ChordRest); seg; seg = seg->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < s->ntracks(); ++track) {
                for (const Tuplet* t = seg->cr(track) ? seg->cr(track)->tuplet() : nullptr; t; t = t->tuplet()) {
                    if (!t->ldata()->isSkipDraw() && !muse::contains(result, t)) {
                        EXPECT_TRUE(t->number() && !t->number()->ldata()->isSkipDraw());
                        result.push_back(t);
                    }
                }
            }
        }
        return result;
    }

    //! Every tuplet, also one without notes: when it starts and what kind it is
    static std::vector<std::string> tuplets(const Score* s)
    {
        std::map<const Tuplet*, std::string> result;
        for (const Segment* seg = s->firstSegment(SegmentType::ChordRest); seg; seg = seg->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < s->ntracks(); ++track) {
                for (const Tuplet* t = seg->cr(track) ? seg->cr(track)->tuplet() : nullptr; t; t = t->tuplet()) {
                    result[t] = std::to_string(t->tick().ticks()) + " staff " + std::to_string(track2staff(track)) + " length "
                                + t->ticks().toString().toStdString() + " ratio " + t->ratio().toString().toStdString()
                                + (t->tuplet() ? " in a tuplet" : "") + (t->isUp() ? " up" : " down");
                }
            }
        }
        std::vector<std::string> sorted;
        for (const auto& pair : result) {
            sorted.push_back(pair.second);
        }
        std::sort(sorted.begin(), sorted.end());
        return sorted;
    }

    void checkSaveAndOpen(const String& name) const
    {
        const char* dir = std::getenv("CHROMAFORTE_TEST_OUTPUT");
        const String path = (dir ? String::fromUtf8(dir) + u"/" : String()) + name + u".mscx";
        ASSERT_TRUE(ScoreRW::saveScore(score, path));
        MasterScore* opened = open(path);
        ASSERT_TRUE(opened);
        EXPECT_EQ(seen(opened), seen(score));
        EXPECT_EQ(tuplets(opened), tuplets(score));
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

TEST_F(Engraving_HiddenLayersTests, beamOverARestInAnotherLayer)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(1, 8), E4, DurationType::V_EIGHTH);
    cursorTo(Fraction(1, 4), 0);
    typeRest(DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    Note* first = noteAt(Fraction(1, 8), E4);
    Note* last = noteAt(Fraction(3, 8), G4);
    ASSERT_TRUE(first && last);
    auto restBetween = [this]() {
        const Segment* segment = score->tick2segment(Fraction(1, 4), true, SegmentType::ChordRest);
        return segment ? toChordRest(segment->element(0)) : nullptr;
    };
    ASSERT_TRUE(restBetween() && restBetween()->isRest() && !toRest(restBetween())->isGap());
    ASSERT_NE(first->track(), restBetween()->track());
    EXPECT_FALSE(first->chord()->beam());

    // All three selected
    auto joinAll = [this](const std::vector<EngravingItem*>& items) {
        score->deselectAll();
        for (EngravingItem* item : items) {
            score->select(item, SelectType::ADD, 0);
        }
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->cmdSetBeamMode(BeamMode::MID);
        score->endCmd();
    };
    joinAll({ first, restBetween(), last });
    ASSERT_TRUE(first->chord()->beam());
    EXPECT_EQ(first->chord()->beam(), last->chord()->beam());
    EXPECT_EQ(first->chord()->beam(), restBetween()->beam());
    checkRestRule();
    checkSaveAndOpen(u"7-beam-over-rest");
    score->undoRedo(true, nullptr);
    EXPECT_FALSE(first->chord()->beam());

    // One at a time, each to what comes before it
    joinAll({ restBetween() });
    joinAll({ last });
    ASSERT_TRUE(first->chord()->beam());
    EXPECT_EQ(first->chord()->beam(), last->chord()->beam());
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

// --- With the keyboard ---

TEST_F(Engraving_HiddenLayersTests, typingAddsBesideLongerNotes)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    cursorTo(Fraction(0, 1));
    type(E4, DurationType::V_EIGHTH);
    EXPECT_EQ(cursor(), Fraction(1, 8));
    type(F4, DurationType::V_EIGHTH);
    EXPECT_EQ(cursor(), Fraction(1, 4));
    type(G4, DurationType::V_HALF);
    EXPECT_EQ(cursor(), Fraction(3, 4));

    ASSERT_TRUE(noteAt(Fraction(0, 1), C5));
    ASSERT_TRUE(noteAt(Fraction(0, 1), E4));
    ASSERT_TRUE(noteAt(Fraction(1, 8), F4));
    ASSERT_TRUE(noteAt(Fraction(1, 4), G4));
    EXPECT_TRUE(noteAt(Fraction(0, 1), C5)->chord()->up());
    EXPECT_FALSE(noteAt(Fraction(0, 1), E4)->chord()->up());
    EXPECT_EQ(shownRests(score->firstMeasure()), (Spans { { Fraction(3, 4), Fraction(1, 4) } }));
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, typingReplacesNotesOfTheSameLength)
{
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    cursorTo(Fraction(0, 1));
    type(G4, DurationType::V_EIGHTH);
    EXPECT_FALSE(noteAt(Fraction(0, 1), E4));
    EXPECT_TRUE(noteAt(Fraction(0, 1), C5));
    ASSERT_TRUE(noteAt(Fraction(0, 1), G4));
    EXPECT_EQ(cursor(), Fraction(1, 8));

    cursorTo(Fraction(0, 1));
    type(F4, DurationType::V_QUARTER);
    EXPECT_FALSE(noteAt(Fraction(0, 1), C5));
    EXPECT_TRUE(noteAt(Fraction(0, 1), G4));
    EXPECT_TRUE(noteAt(Fraction(0, 1), F4));
    EXPECT_EQ(notes().size(), 2u);
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, arrowKeysReachEveryPlace)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    cursorTo(Fraction(0, 1));
    score->inputState().setDuration(DurationType::V_QUARTER);
    const std::vector<Fraction> there { Fraction(1, 8), Fraction(1, 4), Fraction(3, 8), Fraction(1, 2), Fraction(1, 1), Fraction(2, 1) };
    EXPECT_EQ(places(u"next-chord", 6), there);
    const std::vector<Fraction> back { Fraction(1, 1), Fraction(1, 2), Fraction(3, 8), Fraction(1, 4), Fraction(1, 8), Fraction(0, 1),
                                       Fraction(0, 1) };
    EXPECT_EQ(places(u"prev-chord", 7), back);

    // Moving changes nothing in the score. A note can be typed where nothing started before.
    const std::vector<std::string> before = seen(score);
    places(u"next-chord", 3);
    EXPECT_EQ(cursor(), Fraction(3, 8));
    EXPECT_EQ(seen(score), before);
    EXPECT_FALSE(score->firstMeasure()->findSegment(SegmentType::ChordRest, Fraction(3, 8)));
    type(E4, DurationType::V_EIGHTH);
    EXPECT_TRUE(noteAt(Fraction(3, 8), E4));
    EXPECT_TRUE(noteAt(Fraction(0, 1), C5));
    EXPECT_EQ(cursor(), Fraction(1, 2));
    checkRestRule();

    score->undoRedo(true, nullptr);
    EXPECT_EQ(seen(score), before);

    // A finer snap spacing
    cursorTo(Fraction(0, 1));
    score->inputState().setSnapDuration(DurationType::V_16TH);
    EXPECT_EQ(places(u"next-chord", 2), (std::vector<Fraction> { Fraction(1, 16), Fraction(1, 8) }));
}

TEST_F(Engraving_HiddenLayersTests, typingRests)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    const std::vector<std::string> before = seen(score);
    // No rest shows while the half note sounds: only the cursor moves
    cursorTo(Fraction(0, 1));
    typeRest(DurationType::V_QUARTER);
    EXPECT_EQ(cursor(), Fraction(1, 4));
    typeRest(DurationType::V_16TH);
    EXPECT_EQ(cursor(), Fraction(5, 16));
    EXPECT_EQ(seen(score), before);
    type(F4, DurationType::V_EIGHTH);
    EXPECT_TRUE(noteAt(Fraction(5, 16), F4));
    checkRestRule();

    // A note of the same length is replaced
    cursorTo(Fraction(0, 1));
    typeRest(DurationType::V_EIGHTH);
    EXPECT_FALSE(noteAt(Fraction(0, 1), E4));
    EXPECT_TRUE(noteAt(Fraction(0, 1), C5));
    EXPECT_EQ(cursor(), Fraction(1, 8));
    checkRestRule();

    // In silence the rest is split, as in MuseScore
    cursorTo(Fraction(1, 2));
    typeRest(DurationType::V_EIGHTH);
    EXPECT_EQ(cursor(), Fraction(5, 8));
    EXPECT_EQ(shownRests(score->firstMeasure()).front(), std::make_pair(Fraction(1, 2), Fraction(1, 8)));
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, selectingWithTheArrowKeys)
{
    // The same music entered in two orders lands in different layers. The keys may not show it.
    struct Entry {
        Fraction tick;
        int pitch = 0;
        DurationType duration;
    };
    const std::vector<Entry> music {
        { Fraction(0, 1), C5, DurationType::V_HALF }, { Fraction(1, 8), E4, DurationType::V_EIGHTH },
        { Fraction(1, 4), F4, DurationType::V_EIGHTH }, { Fraction(1, 2), G4, DurationType::V_QUARTER },
        { Fraction(1, 2), C4, DurationType::V_EIGHTH }, { Fraction(5, 8), E4, DurationType::V_EIGHTH }
    };
    for (const std::vector<size_t>& order : { std::vector<size_t> { 0, 1, 2, 3, 4, 5 }, std::vector<size_t> { 0, 4, 5, 2, 1, 3 } }) {
        for (size_t i : order) {
            const Entry& e = music[i];
            click(e.tick, e.pitch, e.duration);
        }
        score->inputState().setNoteEntryMode(false);
        score->select(noteAt(Fraction(0, 1), C5));
        EXPECT_EQ(places(u"next-chord", 6), (std::vector<Fraction> { Fraction(1, 8), Fraction(1, 4), Fraction(1, 2), Fraction(5, 8),
                                                                     Fraction(3, 4), Fraction(1, 1) }));
        EXPECT_EQ(places(u"prev-chord", 6), (std::vector<Fraction> { Fraction(3, 4), Fraction(5, 8), Fraction(1, 2), Fraction(1, 4),
                                                                     Fraction(1, 8), Fraction(0, 1) }));

        // Alt and the up and down keys: everything that sounds, then the other staff
        EngravingItem* item = noteAt(Fraction(1, 4), F4);
        item = score->upAlt(item);
        EXPECT_EQ(item, noteAt(Fraction(0, 1), C5));
        EXPECT_EQ(score->upAlt(item), item);
        item = score->downAlt(noteAt(Fraction(1, 2), G4));
        EXPECT_EQ(item, noteAt(Fraction(1, 2), C4));
        item = score->downAlt(item);
        ASSERT_TRUE(item->isRest());
        EXPECT_EQ(item->staffIdx(), staff_idx_t(1));
        EXPECT_FALSE(toRest(item)->isGap());

        // Nothing selected is ever invisible
        for (const String& key : { String(u"next-measure"), String(u"prev-measure"), String(u"next-track"), String(u"prev-track") }) {
            const EngravingItem* selected = score->move(key);
            ASSERT_TRUE(selected);
            EXPECT_FALSE(selected->isRest() && toRest(selected)->isGap());
        }

        while (score->undoStack()->canUndo()) {
            score->undoRedo(true, nullptr);
        }
        score->inputState().setNoteEntryMode(true);
    }
}

TEST_F(Engraving_HiddenLayersTests, noteOverTheBarlineJoinsItsChord)
{
    click(Fraction(0, 1), G4, dotted(DurationType::V_HALF));
    click(Fraction(1, 1), E4, DurationType::V_QUARTER);
    click(Fraction(3, 4), C5, DurationType::V_HALF);
    const Note* second = noteAt(Fraction(1, 1), C5);
    ASSERT_TRUE(second);
    EXPECT_EQ(second->chord(), noteAt(Fraction(1, 1), E4)->chord());
    ASSERT_TRUE(noteAt(Fraction(3, 4), C5)->tieFor());
    EXPECT_EQ(noteAt(Fraction(3, 4), C5)->tieFor()->endNote(), second);
    checkRestRule();
    checkSaveAndOpen(u"11-joins-over-the-barline");

    const std::vector<std::string> full = seen(score);
    score->undoRedo(true, nullptr);
    EXPECT_EQ(notes().size(), 2u);
    score->undoRedo(false, nullptr);
    EXPECT_EQ(seen(score), full);
}

TEST_F(Engraving_HiddenLayersTests, chordOnTheOtherStaff)
{
    click(Fraction(0, 1), C3, DurationType::V_HALF, 1);
    click(Fraction(1, 2), C4, DurationType::V_HALF, 1);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->moveUp(noteAt(Fraction(1, 2), C4, 1)->chord());
    score->endCmd();
    ASSERT_EQ(noteAt(Fraction(1, 2), C4, 1)->chord()->vStaffIdx(), staff_idx_t(0));
    // It sounds on the upper staff now: no rest there. The lower staff stays empty while its line goes on above.
    EXPECT_EQ(shownRests(score->firstMeasure(), 0), (Spans { { Fraction(0, 1), Fraction(1, 2) } }));
    EXPECT_TRUE(shownRests(score->firstMeasure(), 1).empty());
    checkRestRule();
    checkSaveAndOpen(u"12-other-staff");
}

TEST_F(Engraving_HiddenLayersTests, tuplets)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(F4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    EXPECT_EQ(cursor(), Fraction(1, 4));
    ASSERT_TRUE(noteAt(Fraction(1, 12), F4));
    EXPECT_TRUE(noteAt(Fraction(1, 12), F4)->chord()->tuplet());
    EXPECT_TRUE(noteAt(Fraction(0, 1), C5));
    checkRestRule();

    // A note in the middle of the triplet can only be part of it
    click(Fraction(1, 12), C4, DurationType::V_16TH);
    ASSERT_TRUE(noteAt(Fraction(1, 12), C4));
    EXPECT_TRUE(noteAt(Fraction(1, 12), C4)->chord()->tuplet());
    checkRestRule();
    checkSaveAndOpen(u"13-tuplets");
}

// Stage 4 answer: a note made longer keeps the notes after it
TEST_F(Engraving_HiddenLayersTests, longerNoteKeepsTheNextNotes)
{
    for (int i = 0; i < 4; ++i) {
        click(Fraction(i, 4), C4, DurationType::V_QUARTER);
    }
    Note* first = noteAt(Fraction(0, 1), C4);
    Note* second = noteAt(Fraction(1, 4), C4);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    first->chord()->add(Factory::createArticulation(first->chord()));
    Slur* slur = score->addSlur(first->chord(), second->chord(), nullptr);
    score->endCmd();
    const std::vector<std::string> before = seen(score);

    setLength(first, DurationType::V_HALF);

    const std::multiset<std::string> expected {
        noteText(Fraction(0, 1), 0, Fraction(1, 2), C4), noteText(Fraction(1, 4), 0, Fraction(1, 4), C4),
        noteText(Fraction(1, 2), 0, Fraction(1, 4), C4), noteText(Fraction(3, 4), 0, Fraction(1, 4), C4)
    };
    EXPECT_EQ(notes(), expected);
    EXPECT_EQ(noteAt(Fraction(0, 1), C4), first); // the same note, so everything attached to it stays
    EXPECT_EQ(first->chord()->articulations().size(), 1);
    EXPECT_TRUE(first->selected());
    EXPECT_EQ(slur->startCR(), first->chord());
    EXPECT_EQ(slur->endCR(), second->chord());
    EXPECT_EQ(slur->track(), first->track());
    checkRestRule();
    checkSaveAndOpen(u"16-longer-note");

    const std::vector<std::string> after = seen(score);
    score->undoRedo(true, nullptr);
    EXPECT_EQ(seen(score), before);
    EXPECT_EQ(slur->track(), first->track());
    score->undoRedo(false, nullptr);
    EXPECT_EQ(seen(score), after);
}

TEST_F(Engraving_HiddenLayersTests, longerNoteInATuplet)
{
    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(F4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    Note* first = noteAt(Fraction(0, 1), E4);
    Note* second = noteAt(Fraction(1, 12), F4);
    ASSERT_TRUE(first && second);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    first->chord()->add(Factory::createArticulation(first->chord()));
    Slur* slur = score->addSlur(first->chord(), second->chord(), nullptr);
    score->endCmd();
    const std::vector<std::string> before = seen(score);
    const std::vector<std::string> oneTuplet = tuplets(score);
    ASSERT_EQ(oneTuplet.size(), 1u);

    setLength(first, DurationType::V_QUARTER);

    const std::multiset<std::string> longer {
        noteText(Fraction(0, 1), 0, Fraction(1, 4), E4), noteText(Fraction(1, 12), 0, Fraction(1, 8), F4),
        noteText(Fraction(1, 6), 0, Fraction(1, 8), G4)
    };
    EXPECT_EQ(notes(), longer);
    EXPECT_EQ(noteAt(Fraction(0, 1), E4), first); // the same note, so everything attached to it stays
    EXPECT_EQ(first->chord()->articulations().size(), 1);
    EXPECT_TRUE(first->selected());
    EXPECT_EQ(slur->startCR(), first->chord());
    EXPECT_EQ(slur->endCR(), second->chord());
    EXPECT_EQ(first->chord()->actualTicks(), Fraction(1, 6));
    EXPECT_EQ(tuplets(score).size(), 2u); // each of the two parts has its number
    EXPECT_NE(first->chord()->up(), second->chord()->up());
    checkRestRule();
    checkSaveAndOpen(u"30-longer-note-in-tuplet");
    const std::vector<Sound> sounds = play();
    EXPECT_NEAR(soundOf(sounds, E4).length, 333, 25);
    EXPECT_NEAR(soundOf(sounds, F4).start, 166, 2);
    EXPECT_NEAR(soundOf(sounds, F4).length, 166, 15);

    const std::vector<std::string> after = seen(score);
    const std::vector<std::string> twoTuplets = tuplets(score);
    for (int i = 0; i < 2; ++i) {
        score->undoRedo(true, nullptr);
        EXPECT_EQ(seen(score), before);
        EXPECT_EQ(tuplets(score), oneTuplet);
        checkRestRule();
        score->undoRedo(false, nullptr);
        EXPECT_EQ(seen(score), after);
        EXPECT_EQ(tuplets(score), twoTuplets);
        checkRestRule();
        ASSERT_FALSE(HasFailure());
    }

    // As long as the whole tuplet, but not longer
    setLength(first, dotted(DurationType::V_QUARTER));
    EXPECT_EQ(first->chord()->actualTicks(), Fraction(1, 4));
    setLength(first, DurationType::V_HALF);
    EXPECT_EQ(first->chord()->actualTicks(), Fraction(1, 4));
    EXPECT_EQ(notes().size(), 3u);

    // Two notes can be longer at the same time, and so can the notes after them
    setLength(second, DurationType::V_QUARTER);
    EXPECT_EQ(notes(), (std::multiset<std::string> { noteText(Fraction(0, 1), 0, Fraction(3, 8), E4),
                                                     noteText(Fraction(1, 12), 0, Fraction(1, 4), F4),
                                                     noteText(Fraction(1, 6), 0, Fraction(1, 8), G4) }));
    checkRestRule();
    checkSaveAndOpen(u"30-longer-notes-in-tuplet");

    // When they are short again, there is one tuplet again
    setLength(second, DurationType::V_EIGHTH);
    setLength(first, DurationType::V_EIGHTH);
    EXPECT_EQ(seen(score), before);
    EXPECT_EQ(tuplets(score), oneTuplet);
    checkRestRule();

    // The same when the longer note is deleted
    setLength(first, DurationType::V_QUARTER);
    EXPECT_EQ(tuplets(score).size(), 2u);
    remove(first);
    EXPECT_EQ(notes().size(), 2u);
    EXPECT_EQ(tuplets(score).size(), 1u);
    checkRestRule();
    checkSaveAndOpen(u"30-deleted-in-tuplet");

    const std::vector<std::string> last = seen(score);
    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
    }
    EXPECT_TRUE(notes().empty());
    EXPECT_TRUE(tuplets(score).empty());
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
    }
    EXPECT_EQ(seen(score), last);
}

TEST_F(Engraving_HiddenLayersTests, oneTupletNumberForEachSide)
{
    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(F4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    ASSERT_EQ(shownNumbers(score).size(), 1u);
    Note* e = noteAt(Fraction(0, 1), E4);
    Note* f = noteAt(Fraction(1, 12), F4);
    Note* g = noteAt(Fraction(1, 6), G4);

    // The E below, the others above
    setLength(e, DurationType::V_QUARTER);
    ASSERT_EQ(shownNumbers(score).size(), 2u);
    EXPECT_NE(shownNumbers(score)[0]->isUp(), shownNumbers(score)[1]->isUp());

    // Three layers now, and still not two numbers on one side
    setLength(e, dotted(DurationType::V_QUARTER));
    setLength(f, DurationType::V_QUARTER);
    ASSERT_EQ(tuplets(score).size(), 3u);
    ASSERT_EQ(shownNumbers(score).size(), 2u);
    EXPECT_NE(shownNumbers(score)[0]->isUp(), shownNumbers(score)[1]->isUp());
    EXPECT_EQ(e->chord()->up(), f->chord()->up());
    EXPECT_NE(f->chord()->up(), g->chord()->up());

    // From the first to the last of the notes it stands for
    const Tuplet* low = shownNumbers(score)[0]->isUp() ? shownNumbers(score)[1] : shownNumbers(score)[0];
    EXPECT_TRUE(low->hasBracket());
    EXPECT_LT(low->pagePos().x() + low->p1().x(), e->pagePos().x() + e->headWidth());
    EXPECT_GE(low->pagePos().x() + low->p2().x(), f->pagePos().x());

    // What is changed on the number goes for all of them. To the other side: one number is left
    const std::vector<std::string> before = tuplets(score);
    score->select(const_cast<Tuplet*>(low));
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->cmdFlip();
    score->endCmd();
    EXPECT_EQ(shownNumbers(score).size(), 1u);
    checkSaveAndOpen(u"34-one-tuplet-number");
    score->undoRedo(true, nullptr);
    EXPECT_EQ(shownNumbers(score).size(), 2u);
    EXPECT_EQ(tuplets(score), before);

    for (bool withKey : { true, false }) {
        low = shownNumbers(score)[0]->isUp() ? shownNumbers(score)[1] : shownNumbers(score)[0];
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        if (withKey) {
            score->select(const_cast<Tuplet*>(low));
            score->cmdToggleVisible();
        } else {
            const_cast<Tuplet*>(low)->undoChangeProperty(Pid::VISIBLE, false);
        }
        score->endCmd();
        EXPECT_FALSE(e->chord()->tuplet()->visible());
        EXPECT_FALSE(f->chord()->tuplet()->visible());
        EXPECT_TRUE(g->chord()->tuplet()->visible());
        score->undoRedo(true, nullptr);
        EXPECT_TRUE(e->chord()->tuplet()->visible());
        EXPECT_TRUE(f->chord()->tuplet()->visible());
    }

    // Deleting the number deletes the notes that it stands for
    low = shownNumbers(score)[0]->isUp() ? shownNumbers(score)[1] : shownNumbers(score)[0];
    remove(const_cast<Tuplet*>(low));
    EXPECT_EQ(notes(), std::multiset<std::string> { noteText(Fraction(1, 6), 0, Fraction(1, 8), G4) });
    EXPECT_EQ(shownNumbers(score).size(), 1u);
    checkRestRule();
    score->undoRedo(true, nullptr);
    EXPECT_EQ(notes().size(), 3u);
    EXPECT_EQ(tuplets(score), before);
}

TEST_F(Engraving_HiddenLayersTests, typingInTheMiddleOfATuplet)
{
    const Fraction second(1, 12);
    auto start = [&]() {
        while (score->undoStack()->canUndo()) {
            score->undoRedo(true, nullptr);
        }
        cursorTo(Fraction(0, 1));
        typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
        type(E4, DurationType::V_EIGHTH);
        type(F4, DurationType::V_EIGHTH);
        type(G4, DurationType::V_EIGHTH);
    };
    const std::multiset<std::string> triplet {
        noteText(Fraction(0, 1), 0, Fraction(1, 8), E4), noteText(second, 0, Fraction(1, 8), F4),
        noteText(Fraction(1, 6), 0, Fraction(1, 8), G4)
    };
    auto with = [&](const std::string& added) {
        std::multiset<std::string> all = triplet;
        all.insert(added);
        return all;
    };

    // Longer, shorter: with the mouse and with the keyboard
    for (const TDuration& length : { TDuration(DurationType::V_QUARTER), TDuration(DurationType::V_16TH) }) {
        for (bool withMouse : { true, false }) {
            start();
            ASSERT_EQ(notes(), triplet);
            if (withMouse) {
                click(second, C5, length);
            } else {
                cursorTo(second);
                type(C5, length);
            }
            EXPECT_EQ(notes(), with(noteText(second, 0, length.fraction(), C5)));
            EXPECT_EQ(noteAt(second, C5)->chord()->actualTicks(), length.fraction() * Fraction(2, 3));
            EXPECT_EQ(tuplets(score).size(), 2u);
            EXPECT_EQ(shownNumbers(score).size(), 2u);
            EXPECT_EQ(cursor(), second + length.fraction() * Fraction(2, 3));
            checkRestRule();
            checkSaveAndOpen(u"35-typed-in-tuplet");
            score->undoRedo(true, nullptr);
            EXPECT_EQ(notes(), triplet);
            EXPECT_EQ(tuplets(score).size(), 1u);
            score->undoRedo(false, nullptr);
            EXPECT_EQ(notes(), with(noteText(second, 0, length.fraction(), C5)));
            ASSERT_FALSE(HasFailure());
        }
    }

    // The next one goes on in the same tuplet
    start();
    cursorTo(second);
    type(C5, DurationType::V_16TH);
    type(B4, DurationType::V_16TH);
    type(A4, DurationType::V_EIGHTH);
    EXPECT_EQ(notes(), (std::multiset<std::string> {
        noteText(Fraction(0, 1), 0, Fraction(1, 8), E4), noteText(second, 0, Fraction(1, 8), F4),
        noteText(second, 0, Fraction(1, 16), C5), noteText(Fraction(1, 8), 0, Fraction(1, 16), B4),
        noteText(Fraction(1, 6), 0, Fraction(1, 8), A4) // the same length as the G: takes its place, as everywhere
    }));
    EXPECT_EQ(tuplets(score).size(), 2u);

    // Longer than the rest of the tuplet: it goes on after it
    start();
    cursorTo(second);
    type(C5, DurationType::V_HALF);
    std::multiset<std::string> all = with(noteText(second, 0, Fraction(1, 4), C5));
    all.insert(noteText(Fraction(1, 4), 0, Fraction(1, 4), C5));
    EXPECT_EQ(notes(), all);
    EXPECT_TRUE(noteAt(second, C5)->tieFor());
    checkTies();
    checkRestRule();

    // The same length joins with the mouse and replaces with the keyboard, as does a rest
    start();
    click(second, C5, DurationType::V_EIGHTH);
    EXPECT_EQ(notes(), with(noteText(second, 0, Fraction(1, 8), C5)));
    EXPECT_EQ(tuplets(score).size(), 1u);
    start();
    cursorTo(second);
    type(C5, DurationType::V_EIGHTH);
    EXPECT_EQ(notes().size(), 3u);
    EXPECT_EQ(tuplets(score).size(), 1u);
    start();
    cursorTo(second);
    typeRest(DurationType::V_EIGHTH);
    EXPECT_EQ(notes().size(), 2u);
    EXPECT_EQ(tuplets(score).size(), 1u);

    // A tuplet that is typed there goes in alongside too
    start();
    cursorTo(second);
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    EXPECT_EQ(notes(), triplet);
    type(C5, DurationType::V_EIGHTH);
    EXPECT_EQ(notes(), with(noteText(second, 0, Fraction(1, 8), C5)));
    EXPECT_EQ(noteAt(second, C5)->chord()->actualTicks(), Fraction(1, 18));
    checkRestRule();
    checkSaveAndOpen(u"35-tuplet-typed-in-tuplet");

    // So does one that is filled under a note written with the same length
    for (bool withMouse : { true, false }) {
        while (score->undoStack()->canUndo()) {
            score->undoRedo(true, nullptr);
        }
        click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
        cursorTo(Fraction(0, 1));
        typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
        if (withMouse) {
            click(Fraction(0, 1), C5, DurationType::V_EIGHTH);
        } else {
            type(C5, DurationType::V_EIGHTH);
        }
        ASSERT_TRUE(noteAt(Fraction(0, 1), E4) && noteAt(Fraction(0, 1), C5));
        EXPECT_EQ(noteAt(Fraction(0, 1), E4)->chord()->actualTicks(), Fraction(1, 8));
        EXPECT_EQ(noteAt(Fraction(0, 1), C5)->chord()->actualTicks(), Fraction(1, 12));
        checkRestRule();
    }
}

TEST_F(Engraving_HiddenLayersTests, tupletsInAPart)
{
    // A part shows the same notes, so it has to follow every change
    Score* part = score->createScore();
    Excerpt* excerpt = new Excerpt(score);
    excerpt->setExcerptScore(part);
    part->setExcerpt(excerpt);
    score->excerpts().push_back(excerpt);
    excerpt->setName(u"Piano");
    excerpt->setParts({ score->parts().front() });
    Excerpt::createExcerpt(excerpt);

    auto check = [&]() {
        for (Score* s : { static_cast<Score*>(score), part }) {
            s->setLayoutAll();
            s->update();
        }
        EXPECT_EQ(notes(part), notes());
        EXPECT_EQ(tuplets(part), tuplets(score));
        EXPECT_EQ(shownNumbers(part).size(), shownNumbers(score).size());
        EXPECT_EQ(seen(part), seen(score));
        checkRestRule();
    };

    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(F4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    check();
    const std::multiset<std::string> triplet = notes();
    setLength(noteAt(Fraction(0, 1), E4), DurationType::V_QUARTER);
    EXPECT_EQ(notes().size(), 3u);
    check();
    click(Fraction(1, 12), C5, DurationType::V_QUARTER);
    EXPECT_EQ(notes().size(), 4u);
    check();
    setLength(noteAt(Fraction(0, 1), E4), DurationType::V_EIGHTH);
    check();
    remove(noteAt(Fraction(1, 12), C5));
    check();
    EXPECT_EQ(notes(), triplet);
    EXPECT_EQ(tuplets(score).size(), 1u);
    const std::vector<std::string> last = seen(score);
    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
        check();
        ASSERT_FALSE(HasFailure());
    }
    EXPECT_TRUE(notes().empty());
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
        check();
        ASSERT_FALSE(HasFailure());
    }
    EXPECT_EQ(seen(score), last);
}

TEST_F(Engraving_HiddenLayersTests, longerNoteInATupletInATuplet)
{
    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_HALF); // three quarters
    cursorTo(Fraction(1, 6));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER); // three eighths in the time of the second one
    cursorTo(Fraction(0, 1));
    type(C4, DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(F4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    type(C5, DurationType::V_QUARTER);
    ASSERT_EQ(notes().size(), 5u);
    ASSERT_EQ(tuplets(score).size(), 2u);
    const std::vector<std::string> before = seen(score);
    const std::vector<std::string> tupletsBefore = tuplets(score);

    Note* inner = noteAt(Fraction(1, 6), E4);
    ASSERT_TRUE(inner);
    setLength(inner, DurationType::V_QUARTER);
    EXPECT_EQ(notes().size(), 5u);
    EXPECT_EQ(inner->chord()->actualTicks(), Fraction(1, 9));
    EXPECT_EQ(tuplets(score).size(), 4u);
    checkRestRule();
    checkSaveAndOpen(u"31-longer-note-in-nested-tuplet");
    setLength(inner, DurationType::V_EIGHTH);
    EXPECT_EQ(seen(score), before);
    EXPECT_EQ(tuplets(score), tupletsBefore);

    // The first note over all of the tuplet in the middle
    Note* outer = noteAt(Fraction(0, 1), C4);
    setLength(outer, DurationType::V_HALF);
    EXPECT_EQ(notes().size(), 5u);
    EXPECT_EQ(outer->chord()->actualTicks(), Fraction(1, 3));
    EXPECT_EQ(tuplets(score).size(), 3u);
    checkRestRule();
    checkSaveAndOpen(u"31-longer-note-over-nested-tuplet");
    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
    }
    EXPECT_TRUE(tuplets(score).empty());
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
    }
    EXPECT_EQ(notes().size(), 5u);
    EXPECT_EQ(tuplets(score).size(), 3u);
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, longerNoteInATupletThatIsTied)
{
    cursorTo(Fraction(0, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    type(E4, DurationType::V_EIGHTH);
    type(E4, DurationType::V_EIGHTH);
    type(G4, DurationType::V_EIGHTH);
    Note* first = noteAt(Fraction(0, 1), E4);
    score->select(first);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->cmdToggleTie();
    score->endCmd();
    ASSERT_TRUE(first->tieFor());

    // Up to the end: the tied note is the rest of the same one, the G is a next note
    setLength(first, dotted(DurationType::V_QUARTER));
    EXPECT_EQ(notes(), (std::multiset<std::string> { noteText(Fraction(0, 1), 0, Fraction(3, 8), E4),
                                                     noteText(Fraction(1, 6), 0, Fraction(1, 8), G4) }));
    EXPECT_FALSE(first->tieFor());
    checkTies();
    checkRestRule();
    checkSaveAndOpen(u"32-longer-tied-note-in-tuplet");
}

TEST_F(Engraving_HiddenLayersTests, emptyTupletIsSaved)
{
    click(Fraction(0, 1), C5, DurationType::V_WHOLE);
    cursorTo(Fraction(1, 4));
    typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
    cursorTo(Fraction(1, 2));
    typeTuplet(Fraction(5, 4), DurationType::V_QUARTER);
    // And one where nothing sounds
    cursorTo(Fraction(1, 1));
    typeTuplet(Fraction(3, 2), DurationType::V_HALF);
    ASSERT_EQ(tuplets(score).size(), 3u);
    checkRestRule();
    checkSaveAndOpen(u"33-empty-tuplets");

    // Again, from what was opened
    MasterScore* opened = open(u"33-empty-tuplets.mscx");
    if (opened) { // not when CHROMAFORTE_TEST_OUTPUT is set
        const std::vector<std::string> before = tuplets(score);
        delete score;
        score = opened;
        EXPECT_EQ(tuplets(score), before);
        checkRestRule();
        // Its rests show when the note above is gone, and notes can be typed in it
        score->inputState().setNoteEntryMode(true);
        cursorTo(Fraction(1, 4));
        type(E4, DurationType::V_EIGHTH);
        ASSERT_TRUE(noteAt(Fraction(1, 4), E4));
        EXPECT_TRUE(noteAt(Fraction(1, 4), E4)->chord()->tuplet());
        remove(noteAt(Fraction(0, 1), C5));
        checkRestRule();
        EXPECT_EQ(shownRests(score->firstMeasure()).size(), 1u + 2u + 5u + 1u);
        checkSaveAndOpen(u"33-tuplets-again");
    }
}

TEST_F(Engraving_HiddenLayersTests, longerNoteOverTheBarline)
{
    click(Fraction(0, 1), C4, dotted(DurationType::V_HALF));
    click(Fraction(3, 4), E4, DurationType::V_QUARTER);
    click(Fraction(1, 1), G4, DurationType::V_QUARTER);

    setLength(noteAt(Fraction(3, 4), E4), DurationType::V_HALF);

    const std::multiset<std::string> expected {
        noteText(Fraction(0, 1), 0, Fraction(3, 4), C4),
        noteText(Fraction(3, 4), 0, Fraction(1, 4), E4), noteText(Fraction(1, 1), 0, Fraction(1, 4), E4),
        noteText(Fraction(1, 1), 0, Fraction(1, 4), G4)
    };
    EXPECT_EQ(notes(), expected);
    ASSERT_TRUE(noteAt(Fraction(3, 4), E4)->tieFor());
    EXPECT_EQ(noteAt(Fraction(3, 4), E4)->tieFor()->endNote(), noteAt(Fraction(1, 1), E4));
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, longerNoteWhenAllLayersAreTaken)
{
    click(Fraction(0, 1), C4, DurationType::V_QUARTER);
    std::set<Fraction> lengths;
    for (DurationType type : { DurationType::V_HALF, DurationType::V_QUARTER, DurationType::V_EIGHTH, DurationType::V_16TH,
                               DurationType::V_32ND, DurationType::V_64TH }) {
        for (int dots = 0; dots < 3 && lengths.size() < VOICES; ++dots) {
            TDuration d(type);
            d.setDots(dots);
            if (d.fraction() <= Fraction(3, 4) && lengths.insert(d.fraction()).second) {
                EXPECT_TRUE(click(Fraction(1, 4), C4 + int(lengths.size()), d));
            }
        }
    }
    ASSERT_EQ(lengths.size(), VOICES);

    const std::vector<std::string> before = seen(score);
    setLength(noteAt(Fraction(0, 1), C4), DurationType::V_HALF);
    EXPECT_EQ(seen(score), before); // refused, nothing is lost
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, openingScoresFromMuseScore)
{
    // Voice 1: quarter, rest, half. Voice 2: rests under notes, and a rest where voice 1 rests too.
    setAsInMuseScore(0, { { C5, DurationType::V_QUARTER }, { -1, DurationType::V_QUARTER }, { C5, DurationType::V_HALF } });
    setAsInMuseScore(1, { { -1, DurationType::V_EIGHTH }, { E4, DurationType::V_EIGHTH }, { -1, DurationType::V_EIGHTH },
                          { F4, DurationType::V_EIGHTH } });
    const std::multiset<std::string> notesBefore = notes();
    ASSERT_GT(shownRests(score->firstMeasure()).size(), 1u);

    hiddenlayers::prepareAfterReading(score);
    score->setLayoutAll();
    score->update();
    EXPECT_EQ(shownRests(score->firstMeasure()), (Spans { { Fraction(1, 4), Fraction(1, 8) } }));
    EXPECT_EQ(notes(), notesBefore);
    checkRestRule();
    checkSaveAndOpen(u"14-from-musescore");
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
    std::mt19937 random(static_cast<unsigned int>(GTEST_FLAG_GET(random_seed)));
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
        checkSlurs();
        checkTies();
        ASSERT_FALSE(HasFailure()) << "after change " << i;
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

TEST_F(Engraving_HiddenLayersTests, randomTyping)
{
    // The same with the keyboard only: letters, rests, tuplets and arrow keys
    std::mt19937 random(static_cast<unsigned int>(GTEST_FLAG_GET(random_seed)) + 1);
    auto pick = [&random](int count) { return int(random() % count); };
    const std::vector<TDuration> lengths {
        DurationType::V_HALF, dotted(DurationType::V_QUARTER), DurationType::V_QUARTER, DurationType::V_EIGHTH, DurationType::V_16TH
    };
    const std::vector<int> pitches { C4, 62, E4, F4, G4, 69, 71, C5 };
    const std::vector<std::string> blank = seen(score);
    const Fraction lastPlace = score->lastMeasure()->tick();

    for (int i = 0; i < 400; ++i) {
        if (i % 40 == 0 || cursor() >= lastPlace) {
            cursorTo(Fraction(pick(4), 4), pick(2));
        }
        const TDuration length = lengths[pick(int(lengths.size()))];
        const Fraction tick = cursor();
        const staff_idx_t staffIdx = score->inputState().staffIdx();
        const std::multiset<std::string> notesBefore = notes();
        switch (pick(7)) {
        case 6: {
            // Another length for a note that is there already
            std::vector<Note*> all;
            for (Segment* s = measureAt(tick)->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
                for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                    if (s->cr(track) && s->cr(track)->isChord()) {
                        all.push_back(toChord(s->cr(track))->upNote());
                    }
                }
            }
            if (all.empty()) {
                break;
            }
            Note* note = all[pick(int(all.size()))];
            const Tuplet* tuplet = note->chord()->tuplet();
            const size_t before = struckNotes();
            // As in MuseScore: when the length of a tied note changes, what is left of the tied notes after it is struck
            const Fraction end = note->tick() + (tuplet ? length.fraction() / tuplet->ratio() : length.fraction());
            const bool refused = tuplet && end > tuplet->endTick();
            size_t untied = 0;
            for (const Note* n : note->chord()->notes()) {
                const Note* last = n->tieFor() ? n->lastTiedNote() : nullptr;
                untied += last && !refused && length.fraction() != note->chord()->ticks() && last->tick() >= end;
            }
            setLength(note, length);
            ASSERT_EQ(struckNotes(), before + untied) << "after change " << i;
            ASSERT_TRUE(!refused || notes() == notesBefore) << "after change " << i;
            break;
        }
        case 0:
            score->move(pick(2) ? String(u"next-chord") : String(u"prev-chord"));
            ASSERT_EQ(notes(), notesBefore);
            break;
        case 1:
            typeRest(length);
            break;
        case 2:
            if (pick(4) == 0 && tick.reduced().denominator() <= 4 && !(score->inputState().cr() && score->inputState().cr()->tuplet())) {
                typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
            }
            break;
        default: {
            const int pitch = pitches[pick(int(pitches.size()))] - (staffIdx ? 12 : 0);
            const Segment* segment = score->tick2segment(tick, true, SegmentType::ChordRest);
            const track_idx_t track = hiddenlayers::trackForNewNote(score, staffIdx, tick, length.fraction());
            const ChordRest* same = segment && track != muse::nidx && segment->cr(track) && segment->cr(track)->isChord()
                                    ? segment->cr(track) : nullptr;
            ASSERT_TRUE(!same || same->ticks() == length.fraction()) << "after change " << i;
            const size_t replaced = same ? toChord(same)->notes().size() : 0;
            const bool inTuplet = segment && track != muse::nidx && segment->cr(track) && segment->cr(track)->tuplet();
            type(pitch, length);
            if (track == muse::nidx) {
                ASSERT_EQ(notes(), notesBefore) << "after change " << i;
                Fraction from = tick;
                Fraction to = tick + length.fraction();
                for (track_idx_t t = staff2track(staffIdx); segment && t < staff2track(staffIdx + 1); ++t) {
                    if (hiddenlayers::isTupletTick(measureAt(tick), tick) && segment->cr(t) && segment->cr(t)->tuplet()) {
                        from = std::min(from, segment->cr(t)->topTuplet()->tick()); // it needs a tuplet of its own
                        to = std::max(to, segment->cr(t)->topTuplet()->endTick());
                    }
                }
                for (track_idx_t t = staff2track(staffIdx); t < staff2track(staffIdx + 1); ++t) {
                    ASSERT_TRUE(isTaken(t, from, to)) << "after change " << i << ": layer " << track2voice(t);
                }
                break;
            }
            ASSERT_TRUE(noteAt(tick, pitch, staffIdx)) << "after change " << i << ": length " << length.fraction().toString().toStdString()
                                                       << " at " << tick.toString().toStdString();
            if (!same) {
                const std::multiset<std::string> notesAfter = notes();
                ASSERT_TRUE(std::includes(notesAfter.begin(), notesAfter.end(), notesBefore.begin(), notesBefore.end()))
                    << "after change " << i;
            }
            if (replaced && !inTuplet && tick + length.fraction() <= measureAt(tick)->endTick()) {
                ASSERT_EQ(notes().size(), notesBefore.size() - replaced + 1) << "after change " << i;
                ASSERT_EQ(cursor(), tick + length.fraction()) << "after change " << i;
            }
        }
        }
        checkRestRule();
        checkTies();
        ASSERT_FALSE(HasFailure()) << "after change " << i;
        const Segment* segment = score->inputState().segment();
        ASSERT_TRUE(segment && score->tick2segment(segment->tick(), false, SegmentType::ChordRest) == segment) << "after change " << i;
    }
    checkSaveAndOpen(u"15-random-typing");

    const std::vector<std::string> full = seen(score);
    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
    }
    EXPECT_EQ(seen(score), blank);
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
    }
    EXPECT_EQ(seen(score), full);
}

// --- Written markings (SPEC.md, section 3.5) ---

TEST_F(Engraving_HiddenLayersTests, markingsGoToTheNextNoteOnTheStaff)
{
    // The next note after the eighths is in another layer
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    click(Fraction(1, 8), F4, DurationType::V_EIGHTH);
    click(Fraction(1, 4), G4, DurationType::V_QUARTER);
    Note* eighth = noteAt(Fraction(1, 8), F4);
    Note* last = noteAt(Fraction(1, 4), G4);
    ASSERT_TRUE(eighth && last);
    ASSERT_NE(eighth->track(), last->track());

    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    Slur* slur = score->addSlur(eighth->chord(), nullptr, nullptr);
    Slur* fromQuarter = score->addSlur(noteAt(Fraction(0, 1), C5)->chord(), nullptr, nullptr);
    score->endCmd();
    EXPECT_EQ(slur->endCR(), last->chord());
    EXPECT_EQ(fromQuarter->endCR(), last->chord()); // not to the eighth under it
    // On the side of the stems: the quarter is the upper note, the eighth the lower
    EXPECT_TRUE(fromQuarter->up());
    EXPECT_FALSE(slur->up());
    EXPECT_EQ(SLine::guessFinalNote(eighth), last); // glissandos
    checkSaveAndOpen(u"17-slurs");
}

TEST_F(Engraving_HiddenLayersTests, linesCoverTheSelectedTime)
{
    // Layer 0 has a long note that starts before the selection
    click(Fraction(0, 1), C5, dotted(DurationType::V_HALF));
    click(Fraction(1, 4), E4, DurationType::V_QUARTER);
    click(Fraction(1, 2), G4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C3, DurationType::V_WHOLE, 1);

    for (staff_idx_t staves : { 1, 2 }) {
        selectRange(Fraction(1, 4), Fraction(3, 4), 0, staves);
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        const std::vector<Hairpin*> hairpins = score->addHairpins(HairpinType::CRESC_HAIRPIN);
        score->endCmd();
        ASSERT_EQ(hairpins.size(), staves);
        for (const Hairpin* hairpin : hairpins) {
            EXPECT_EQ(hairpin->tick(), Fraction(1, 4));
            EXPECT_EQ(hairpin->tick2(), Fraction(3, 4));
            EXPECT_EQ(hairpin->track(), staff2track(hairpin->staffIdx()));
            EXPECT_EQ(hairpin->voiceAssignment(), VoiceAssignment::ALL_VOICE_IN_STAFF);
        }
    }

    selectRange(Fraction(1, 4), Fraction(3, 4), 0, 1);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->cmdAddOttava(OttavaType::OTTAVA_8VA);
    score->endCmd();
    int ottavas = 0;
    for (const auto& [tick, spanner] : score->spannerMap().map()) {
        if (spanner->isOttava()) {
            ++ottavas;
            EXPECT_EQ(spanner->tick(), Fraction(1, 4));
            EXPECT_EQ(spanner->tick2(), Fraction(3, 4));
        }
    }
    EXPECT_EQ(ottavas, 1);

    selectRange(Fraction(0, 1), Fraction(1, 1), 0, 2);
    const auto chords = hiddenlayers::outerChords(score->selection(), 0);
    EXPECT_EQ(chords.first, noteAt(Fraction(0, 1), C5)->chord());
    EXPECT_EQ(chords.second, noteAt(Fraction(1, 2), G4)->chord());
}

TEST_F(Engraving_HiddenLayersTests, markingsAboveOrBelow)
{
    // Alone on the staff, but not in the first layer
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C5, DurationType::V_EIGHTH);
    click(Fraction(1, 4), G4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C5, dotted(DurationType::V_QUARTER));
    Note* upper = noteAt(Fraction(0, 1), C5);
    Note* lower = noteAt(Fraction(0, 1), E4);

    for (Note* note : { upper, lower }) {
        Fermata* fermata = Factory::createFermata(score->dummy()->segment());
        fermata->setSymIdAndTimeStretch(SymId::fermataAbove);
        const EngravingItem* dropped = drop(fermata, note);
        ASSERT_TRUE(dropped);
        EXPECT_EQ(dropped->placement(), note == upper ? PlacementV::ABOVE : PlacementV::BELOW);
        const EngravingItem* breath = drop(Factory::createBreath(score->dummy()->segment()), note);
        ASSERT_TRUE(breath);
        EXPECT_EQ(breath->placement(), note == upper ? PlacementV::ABOVE : PlacementV::BELOW);
    }
}

TEST_F(Engraving_HiddenLayersTests, twoNoteTremolo)
{
    // The second quarter is in another layer than the first
    click(Fraction(0, 1), C5, dotted(DurationType::V_HALF));
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    remove(noteAt(Fraction(0, 1), C5));
    click(Fraction(1, 4), G4, DurationType::V_QUARTER);
    Note* first = noteAt(Fraction(0, 1), E4);
    Note* second = noteAt(Fraction(1, 4), G4);
    ASSERT_TRUE(first && second);
    ASSERT_NE(first->track(), second->track());
    const std::vector<std::string> before = seen(score);

    TremoloTwoChord* tremolo = Factory::createTremoloTwoChord(score->dummy()->chord());
    tremolo->setTremoloType(TremoloType::C16);
    drop(tremolo, first);
    ASSERT_TRUE(first->chord()->tremoloTwoChord());
    EXPECT_EQ(first->chord()->tremoloTwoChord()->chord2(), second->chord());
    EXPECT_EQ(first->track(), second->track());
    EXPECT_EQ(notes().size(), 2u);
    checkRestRule();
    checkSaveAndOpen(u"18-two-note-tremolo");
    score->undoRedo(true, nullptr);
    EXPECT_EQ(seen(score), before);
    score->undoRedo(false, nullptr);
    EXPECT_TRUE(first->chord()->tremoloTwoChord());

    // One of them longer: they are no longer a pair
    setLength(first, DurationType::V_HALF);
    EXPECT_FALSE(first->chord()->tremoloTwoChord());
    EXPECT_FALSE(second->chord()->tremoloTwoChord());
    EXPECT_EQ(notes().size(), 2u);
    checkRestRule();
}

TEST_F(Engraving_HiddenLayersTests, extendingToTheNextNote)
{
    click(Fraction(0, 1), C5, DurationType::V_WHOLE);
    click(Fraction(0, 1), E4, DurationType::V_EIGHTH);
    click(Fraction(0, 1), G4, DurationType::V_EIGHTH);
    click(Fraction(3, 4), F4, DurationType::V_QUARTER);

    // The whole chord
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->select(noteAt(Fraction(0, 1), E4));
    score->select(noteAt(Fraction(0, 1), G4), SelectType::ADD);
    score->cmdExtendToNextNote();
    score->endCmd();
    EXPECT_EQ(noteAt(Fraction(0, 1), E4)->chord()->ticks(), Fraction(3, 4));
    EXPECT_EQ(noteAt(Fraction(0, 1), G4)->chord()->ticks(), Fraction(3, 4));
    EXPECT_EQ(notes().size(), 4u);
    checkRestRule();
    score->undoRedo(true, nullptr);

    // One note of it: the rest of the time is tied to it
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->select(noteAt(Fraction(0, 1), E4));
    score->cmdExtendToNextNote();
    score->endCmd();
    EXPECT_EQ(noteAt(Fraction(0, 1), G4)->chord()->ticks(), Fraction(1, 8));
    ASSERT_TRUE(noteAt(Fraction(0, 1), E4)->tieFor());
    EXPECT_FALSE(noteAt(Fraction(0, 1), G4)->tieFor());
    EXPECT_EQ(noteAt(Fraction(0, 1), E4)->lastTiedNote()->chord()->endTick(), Fraction(3, 4));
    checkRestRule();
    checkSaveAndOpen(u"19-extended");
}

TEST_F(Engraving_HiddenLayersTests, everyStaffHasItsOwnDynamics)
{
    using muse::mpe::dynamicLevelFromType;
    using Level = muse::mpe::DynamicType;
    click(Fraction(0, 1), C5, DurationType::V_WHOLE);
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    click(Fraction(1, 4), F4, DurationType::V_QUARTER);
    click(Fraction(1, 2), G4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C3, DurationType::V_WHOLE, 1);
    Note* top = noteAt(Fraction(1, 4), F4);
    ASSERT_NE(track2voice(top->track()), 0);

    // Dropped on a note of any layer: all notes of the staff, and only of this staff
    Dynamic* f = addDynamic(DynamicType::F, top);
    ASSERT_TRUE(f);
    EXPECT_EQ(f->track(), 0);
    EXPECT_EQ(f->voiceAssignment(), VoiceAssignment::ALL_VOICE_IN_STAFF);
    addDynamic(DynamicType::P, noteAt(Fraction(0, 1), C3, 1));

    auto level = [this](staff_idx_t staffIdx, voice_idx_t layer, const Fraction& tick) {
        PlaybackContext ctx;
        ctx.update(score->parts().front()->id(), score, false);
        return ctx.appliableDynamicLevel(staff2track(staffIdx, layer), tick.ticks());
    };
    for (voice_idx_t layer = 0; layer < VOICES; ++layer) {
        EXPECT_EQ(level(0, layer, Fraction(0, 1)), dynamicLevelFromType(Level::Natural));
        EXPECT_EQ(level(0, layer, Fraction(1, 4)), dynamicLevelFromType(Level::f));
        EXPECT_EQ(level(1, layer, Fraction(1, 4)), dynamicLevelFromType(Level::p));
    }
    checkSaveAndOpen(u"20-dynamics");

    // The option for both staves
    f->undoChangeProperty(Pid::VOICE_ASSIGNMENT, VoiceAssignment::ALL_VOICE_IN_INSTRUMENT);
    EXPECT_EQ(level(0, 0, Fraction(1, 4)), dynamicLevelFromType(Level::f));
    EXPECT_EQ(level(1, 0, Fraction(1, 4)), dynamicLevelFromType(Level::f));
}

TEST_F(Engraving_HiddenLayersTests, arpeggioOverNotesOfDifferentLengths)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    click(Fraction(0, 1), G4, DurationType::V_WHOLE);
    click(Fraction(0, 1), C3, DurationType::V_WHOLE, 1);
    click(Fraction(0, 1), C3 + 7, DurationType::V_HALF, 1);

    auto pitches = [](const Arpeggio* arpeggio) {
        std::vector<int> result;
        for (const Chord* c : arpeggio->chords()) {
            for (const Note* n : c->notes()) {
                result.push_back(n->pitch());
            }
        }
        return result;
    };
    auto starts = [this](const std::vector<int>& order) {
        const std::vector<Sound> sounds = play();
        std::vector<int> result;
        for (int pitch : order) {
            result.push_back(soundOf(sounds, pitch).start);
        }
        return result;
    };

    // Dropped on one of them, it is for all that start there on the staff
    Arpeggio* arpeggio = addArpeggio(noteAt(Fraction(0, 1), E4));
    ASSERT_TRUE(arpeggio);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4 }));
    EXPECT_EQ(arpeggio->topChord()->upNote()->pitch(), C5);
    EXPECT_EQ(arpeggio->bottomChord()->downNote()->pitch(), E4);
    EXPECT_EQ(starts({ C3, C3 + 7, E4, G4, C5 }), std::vector<int>({ 0, 0, 0, 60, 120 }));

    // It covers the notes on the page
    score->doLayout();
    const double top = noteAt(Fraction(0, 1), C5)->pagePos().y();
    const double bottom = noteAt(Fraction(0, 1), E4)->pagePos().y();
    const muse::RectF box = arpeggio->ldata()->bbox().translated(arpeggio->pagePos());
    EXPECT_LE(box.top(), top);
    EXPECT_GE(box.bottom(), bottom);
    for (int pitch : { C5, G4, E4 }) {
        EXPECT_LT(box.right(), noteAt(Fraction(0, 1), pitch)->pagePos().x());
    }

    // The lower handle goes to the other staff, and back
    moveArpeggioEnd(arpeggio, Grip::END, AnchorRebaseDirection::DOWN);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));
    moveArpeggioEnd(arpeggio, Grip::END, AnchorRebaseDirection::UP);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4 }));
    moveArpeggioEnd(arpeggio, Grip::END, AnchorRebaseDirection::DOWN);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));
    moveArpeggioEnd(arpeggio, Grip::END, AnchorRebaseDirection::DOWN);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));
    // The five notes roll one after the other over both staves and all end together with what is written
    EXPECT_EQ(starts({ C3, C3 + 7, E4, G4, C5 }), std::vector<int>({ 0, 60, 120, 180, 240 }));
    const std::vector<Sound> sounds = play();
    EXPECT_NEAR(soundOf(sounds, E4).end(), 500, 20);
    EXPECT_NEAR(soundOf(sounds, C5).end(), 1000, 20);
    EXPECT_NEAR(soundOf(sounds, G4).end(), 2000, 20);
    checkSaveAndOpen(u"21-arpeggio");

    // The upper handle
    moveArpeggioEnd(arpeggio, Grip::START, AnchorRebaseDirection::DOWN);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ G4, E4, C3 + 7, C3 }));
    EXPECT_EQ(starts({ C3, C3 + 7, E4, G4, C5 }), std::vector<int>({ 0, 60, 120, 180, 0 }));
    score->undoRedo(true, nullptr);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));

    // Without one of its notes, the rest stays together; the same when one gets longer and goes to another layer
    remove(noteAt(Fraction(0, 1), G4));
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, E4, C3 + 7, C3 }));
    score->undoRedo(true, nullptr);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));
    click(Fraction(1, 4), F4, DurationType::V_QUARTER);
    setLength(noteAt(Fraction(0, 1), E4), DurationType::V_HALF);
    EXPECT_EQ(pitches(arpeggio), std::vector<int>({ C5, G4, E4, C3 + 7, C3 }));
    checkRestRule();
    checkSaveAndOpen(u"22-arpeggio");

    // Deleting the arpeggio
    remove(arpeggio);
    EXPECT_EQ(starts({ C3, C3 + 7, E4, G4, C5 }), std::vector<int>({ 0, 0, 0, 0, 0 }));
    score->undoRedo(true, nullptr);
    EXPECT_EQ(starts({ C3, C3 + 7, E4, G4, C5 }), std::vector<int>({ 0, 60, 120, 180, 240 }));
}

TEST_F(Engraving_HiddenLayersTests, arpeggioDownwards)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    addArpeggio(noteAt(Fraction(0, 1), C5), ArpeggioType::DOWN);
    const std::vector<Sound> sounds = play();
    EXPECT_EQ(soundOf(sounds, C5).start, 0);
    EXPECT_EQ(soundOf(sounds, E4).start, 60);
}

TEST_F(Engraving_HiddenLayersTests, unaCorda)
{
    using muse::mpe::DYNAMIC_LEVEL_STEP;
    for (int i = 0; i < 8; ++i) {
        click(Fraction(i, 4), i % 2 ? E4 : F4, DurationType::V_QUARTER);
        click(Fraction(i, 4), C3, DurationType::V_QUARTER, 1);
    }
    addDynamic(DynamicType::P, noteAt(Fraction(0, 1), F4));
    const std::vector<Sound> before = play();

    auto add = [this](PlayingTechniqueType type, const Fraction& tick) {
        PlayTechAnnotation* text = Factory::createPlayTechAnnotation(score->dummy()->segment(), type, TextStyleType::STAFF);
        text->setXmlText(type == PlayingTechniqueType::UnaCorda ? u"una corda" : u"tre corde");
        return toPlayTechAnnotation(drop(text, noteAt(tick, tick == Fraction(1, 4) ? E4 : F4)));
    };
    PlayTechAnnotation* unaCorda = add(PlayingTechniqueType::UnaCorda, Fraction(1, 4));
    add(PlayingTechniqueType::TreCorde, Fraction(1, 1));
    Dynamic* f = addDynamic(DynamicType::F, noteAt(Fraction(1, 2), F4));

    // One step softer from there on, on both staves, also when the dynamics change; then as before
    using muse::mpe::dynamicLevelFromType;
    using Level = muse::mpe::DynamicType;
    const std::vector<Sound> sounds = play();
    ASSERT_EQ(sounds.size(), 16u);
    EXPECT_EQ(soundOf(sounds, F4, 0).level, dynamicLevelFromType(Level::p));
    EXPECT_EQ(soundOf(sounds, E4, 500).level, dynamicLevelFromType(Level::pp));
    EXPECT_EQ(soundOf(sounds, F4, 1000).level, dynamicLevelFromType(Level::mf));
    EXPECT_EQ(soundOf(sounds, C3, 0).level, dynamicLevelFromType(Level::Natural));
    EXPECT_EQ(soundOf(sounds, C3, 500).level, dynamicLevelFromType(Level::Natural) - DYNAMIC_LEVEL_STEP);
    EXPECT_EQ(soundOf(sounds, C3, 2000).level, dynamicLevelFromType(Level::Natural));
    EXPECT_EQ(soundOf(sounds, F4, 2000).level, dynamicLevelFromType(Level::f));
    checkSaveAndOpen(u"23-una-corda");

    // Its "Play" option in Properties
    unaCorda->undoChangeProperty(Pid::PLAY, false);
    remove(f);
    EXPECT_EQ(play(), before);
}

TEST_F(Engraving_HiddenLayersTests, accentsOfDynamics)
{
    using muse::mpe::dynamicLevelFromType;
    using Level = muse::mpe::DynamicType;
    for (int i = 0; i < 4; ++i) {
        click(Fraction(i, 4), F4, DurationType::V_QUARTER);
        click(Fraction(i, 4), C3, DurationType::V_QUARTER, 1);
    }
    addDynamic(DynamicType::P, noteAt(Fraction(0, 1), F4));
    addDynamic(DynamicType::PP, noteAt(Fraction(0, 1), C3, 1));
    const std::vector<Sound> before = play();

    for (DynamicType type : { DynamicType::FZ, DynamicType::SF, DynamicType::SFZ }) {
        Dynamic* accent = addDynamic(type, noteAt(Fraction(1, 4), F4));
        std::vector<Sound> sounds = play();
        EXPECT_EQ(soundOf(sounds, F4, 500).level, dynamicLevelFromType(Level::f));
        EXPECT_GT(soundOf(sounds, F4, 500).loudest, soundOf(before, F4, 500).loudest);
        EXPECT_EQ(soundOf(sounds, F4, 1000).level, dynamicLevelFromType(Level::p));
        EXPECT_EQ(soundOf(sounds, C3, 500), soundOf(before, C3, 500));

        // For both staves: after it, each goes on with its own dynamic
        accent->undoChangeProperty(Pid::VOICE_ASSIGNMENT, VoiceAssignment::ALL_VOICE_IN_INSTRUMENT);
        sounds = play();
        EXPECT_EQ(soundOf(sounds, F4, 500).loudest, soundOf(sounds, C3, 500).loudest);
        EXPECT_EQ(soundOf(sounds, F4, 1000).level, dynamicLevelFromType(Level::p));
        EXPECT_EQ(soundOf(sounds, C3, 1000).level, dynamicLevelFromType(Level::pp));
        remove(accent);
        EXPECT_EQ(play(), before);
    }
}

TEST_F(Engraving_HiddenLayersTests, hairpinsOnOneOrBothStaves)
{
    for (int i = 0; i < 8; ++i) {
        click(Fraction(i, 4), F4, DurationType::V_QUARTER);
        click(Fraction(i, 4), C3, DurationType::V_QUARTER, 1);
    }
    addDynamic(DynamicType::P, noteAt(Fraction(0, 1), F4));
    addDynamic(DynamicType::F, noteAt(Fraction(0, 1), C3, 1));

    selectRange(Fraction(0, 1), Fraction(1, 1), 0, 1);
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->addHairpins(HairpinType::CRESC_HAIRPIN);
    score->endCmd();
    ASSERT_EQ(score->spannerMap().map().size(), 1u);
    Hairpin* hairpin = toHairpin(score->spannerMap().map().begin()->second);
    EXPECT_EQ(hairpin->voiceAssignment(), VoiceAssignment::ALL_VOICE_IN_STAFF);

    auto rises = [this](int pitch) {
        const std::vector<Sound> sounds = play();
        return soundOf(sounds, pitch, 0).level < soundOf(sounds, pitch, 1000).level
               && soundOf(sounds, pitch, 1000).level < soundOf(sounds, pitch, 2000).level;
    };
    const int f = muse::mpe::dynamicLevelFromType(muse::mpe::DynamicType::f);
    EXPECT_TRUE(rises(F4));
    EXPECT_EQ(soundOf(play(), C3, 2000).level, f);

    // For both: each from its own level
    hairpin->undoChangeProperty(Pid::VOICE_ASSIGNMENT, VoiceAssignment::ALL_VOICE_IN_INSTRUMENT);
    EXPECT_TRUE(rises(F4));
    EXPECT_TRUE(rises(C3));
    EXPECT_EQ(soundOf(play(), C3, 0).level, f);
    EXPECT_GT(soundOf(play(), C3, 2000).level, f);
    EXPECT_LT(soundOf(play(), F4, 2000).level, f);
    checkSaveAndOpen(u"24-hairpin");
}

TEST_F(Engraving_HiddenLayersTests, sostenutoPedal)
{
    click(Fraction(0, 1), E4, DurationType::V_HALF);
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    click(Fraction(0, 1), C3 + 7, DurationType::V_QUARTER, 1);
    click(Fraction(1, 4), C3, DurationType::V_QUARTER, 1);
    click(Fraction(1, 2), C3 + 7, DurationType::V_HALF, 1);
    click(Fraction(1, 2), G4, DurationType::V_QUARTER);
    click(Fraction(3, 4), E4, DurationType::V_QUARTER);
    click(Fraction(1, 1), E4, DurationType::V_QUARTER);
    click(Fraction(5, 4), G4, DurationType::V_QUARTER);
    const std::vector<Sound> before = play();
    PlaybackModel live(muse::modularity::globalCtx());
    EXPECT_EQ(play(live), before);

    Pedal* pedal = Factory::createPedal(score->dummy());
    pedal->setSostenutoText();
    EXPECT_TRUE(pedal->isSostenuto());
    addLine(pedal, Fraction(1, 4), Fraction(1, 1), 1);

    // Held: what is down when the pedal goes down, on both staves, until it goes up. C5 is over, G4 comes later.
    std::vector<Sound> sounds = play();
    ASSERT_EQ(sounds.size(), before.size());
    EXPECT_EQ(soundOf(sounds, C3).end(), 2000);
    EXPECT_EQ(soundOf(sounds, E4).end(), 1500); // struck again there, ...
    EXPECT_EQ(soundOf(sounds, E4, 1500).end(), 2000); // ... and held by the pedal like the first time
    EXPECT_EQ(soundOf(sounds, C5), soundOf(before, C5));
    EXPECT_EQ(soundOf(sounds, G4), soundOf(before, G4));
    EXPECT_EQ(soundOf(sounds, E4, 2000), soundOf(before, E4, 2000));
    checkSaveAndOpen(u"25-sostenuto");

    // The same while editing, when the app only works out the changed part again
    EXPECT_EQ(play(live), sounds);
    remove(noteAt(Fraction(3, 4), E4));
    sounds = play();
    EXPECT_EQ(soundOf(sounds, E4).end(), 2000);
    EXPECT_EQ(play(live), sounds);
    click(Fraction(3, 4), C3, DurationType::V_QUARTER, 1);
    EXPECT_EQ(play(live), play());
    click(Fraction(1, 1), C3, DurationType::V_QUARTER, 1);
    EXPECT_EQ(play(live), play());

    // As typed text
    pedal->undoChangeProperty(Pid::BEGIN_TEXT, String(u"<i>Sost. Ped.</i>"));
    EXPECT_TRUE(pedal->isSostenuto());
    // As the normal pedal
    pedal->undoChangeProperty(Pid::BEGIN_TEXT, Pedal::PEDAL_SYMBOL);
    EXPECT_FALSE(pedal->isSostenuto());
    EXPECT_LT(soundOf(play(), E4).end(), 1500);
    remove(pedal);
    EXPECT_EQ(play(live), play());
}

TEST_F(Engraving_HiddenLayersTests, everyMarkingChangesThePlayback)
{
    // The note with the marking is not in the first layer
    click(Fraction(0, 1), C4, DurationType::V_WHOLE);
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(1, 2), G4, DurationType::V_HALF);
    click(Fraction(0, 1), C3, DurationType::V_WHOLE, 1);
    const std::vector<Sound> before = play();
    Note* note = noteAt(Fraction(0, 1), C5);
    ASSERT_NE(track2voice(note->track()), 0);

    auto expectChange = [&](EngravingItem* added, const char* name) {
        ASSERT_TRUE(added) << name;
        const std::vector<Sound> after = play();
        EXPECT_NE(after, before) << name;
        // The other notes stay as they are
        EXPECT_EQ(soundOf(after, C4).level, soundOf(before, C4).level) << name;
        EXPECT_EQ(soundOf(after, C3).start, soundOf(before, C3).start) << name;
        remove(added);
        EXPECT_EQ(play(), before) << name;
    };

    const std::vector<std::pair<SymId, const char*> > articulations = {
        { SymId::articAccentAbove, "accent" }, { SymId::articStaccatoAbove, "staccato" },
        { SymId::articStaccatissimoAbove, "staccatissimo" }, { SymId::articTenutoAbove, "tenuto" },
        { SymId::articMarcatoAbove, "marcato" }, { SymId::articTenutoStaccatoAbove, "portato" },
        { SymId::articAccentStaccatoAbove, "accent-staccato" }, { SymId::articMarcatoStaccatoAbove, "marcato-staccato" },
        { SymId::articSoftAccentAbove, "soft accent" }, { SymId::articMarcatoTenutoAbove, "marcato-tenuto" },
        { SymId::articStaccatissimoStrokeAbove, "staccatissimo stroke" }, { SymId::articStaccatissimoWedgeAbove, "staccatissimo wedge" },
        { SymId::articTenutoAccentAbove, "tenuto-accent" }, { SymId::articStressAbove, "stress" },
        { SymId::articUnstressAbove, "unstress" },
    };
    for (const auto& [symbol, name] : articulations) {
        Articulation* a = Factory::createArticulation(score->dummy()->chord());
        a->setSymId(symbol);
        drop(a, note);
        ASSERT_EQ(note->chord()->articulations().size(), 1u) << name;
        expectChange(note->chord()->articulations().front(), name);
    }

    const std::vector<std::pair<SymId, const char*> > ornaments = {
        { SymId::ornamentTrill, "trill" }, { SymId::ornamentTurn, "turn" }, { SymId::ornamentTurnInverted, "inverted turn" },
        { SymId::ornamentTurnSlash, "turn with slash" }, { SymId::ornamentMordent, "mordent" },
        { SymId::ornamentShortTrill, "short trill" }, { SymId::ornamentTremblement, "tremblement" },
        { SymId::ornamentPrallMordent, "prall mordent" }, { SymId::ornamentLinePrall, "line prall" },
        { SymId::ornamentUpPrall, "up prall" }, { SymId::ornamentUpMordent, "up mordent" },
        { SymId::ornamentDownMordent, "down mordent" }, { SymId::ornamentPrallDown, "prall down" },
        { SymId::ornamentPrallUp, "prall up" }, { SymId::ornamentPrecompMordentUpperPrefix, "mordent with upper prefix" },
        { SymId::ornamentPrecompSlide, "slide" },
    };
    for (const auto& [symbol, name] : ornaments) {
        Ornament* o = Factory::createOrnament(score->dummy()->chord());
        o->setSymId(symbol);
        drop(o, note);
        ASSERT_EQ(note->chord()->articulations().size(), 1u) << name;
        expectChange(note->chord()->articulations().front(), name);
    }

    TremoloSingleChord* tremolo = Factory::createTremoloSingleChord(score->dummy()->chord());
    tremolo->setTremoloType(TremoloType::R16);
    drop(tremolo, note);
    expectChange(note->chord()->tremoloSingleChord(), "tremolo");

    Fermata* fermata = Factory::createFermata(score->dummy()->segment());
    fermata->setSymIdAndTimeStretch(SymId::fermataAbove);
    expectChange(drop(fermata, note), "fermata");

    Breath* breath = Factory::createBreath(score->dummy()->segment());
    breath->setSymId(SymId::caesura);
    breath->setPause(2.0);
    drop(breath, note);
    Breath* added = nullptr;
    for (Segment* s = score->firstSegment(SegmentType::Breath); s && !added; s = s->next1(SegmentType::Breath)) {
        added = s->element(note->track()) ? toBreath(s->element(note->track())) : nullptr;
        for (track_idx_t track = 0; !added && track < VOICES; ++track) {
            added = s->element(track) ? toBreath(s->element(track)) : nullptr;
        }
    }
    expectChange(added, "caesura");

    Trill* trill = addLine(Factory::createTrill(score->dummy()), Fraction(0, 1), Fraction(1, 2));
    expectChange(trill, "trill line");
}

TEST_F(Engraving_HiddenLayersTests, markingsInMidiFiles)
{
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(0, 1), E4, DurationType::V_QUARTER);
    click(Fraction(0, 1), C3, DurationType::V_WHOLE, 1);
    click(Fraction(1, 1), E4, DurationType::V_WHOLE);
    Arpeggio* arpeggio = addArpeggio(noteAt(Fraction(0, 1), E4));
    moveArpeggioEnd(arpeggio, Grip::END, AnchorRebaseDirection::DOWN);
    Pedal* pedal = Factory::createPedal(score->dummy());
    pedal->setSostenutoText();
    addLine(pedal, Fraction(0, 1), Fraction(1, 1), 1);
    addLine(Factory::createPedal(score->dummy()), Fraction(1, 1), Fraction(2, 1), 1);
    for (const auto& [type, tick] : { std::make_pair(PlayingTechniqueType::UnaCorda, Fraction(0, 1)),
                                      std::make_pair(PlayingTechniqueType::TreCorde, Fraction(1, 1)) }) {
        PlayTechAnnotation* text = Factory::createPlayTechAnnotation(score->dummy()->segment(), type, TextStyleType::STAFF);
        text->setXmlText(u"text");
        drop(text, noteAt(tick, E4));
    }

    EventsHolder events;
    CompatMidiRendererInternal::Context context;
    CompatMidiRender::renderScore(score, events, context, true);
    std::map<int, int> starts;
    std::map<int, std::vector<int> > controllers; // on, off, on, off, ...
    for (size_t channel = 0; channel < events.size(); ++channel) {
        for (const auto& [tick, event] : events[channel]) {
            if (event.type() == ME_NOTEON && event.velo() > 0) {
                starts.emplace(event.pitch(), tick);
            } else if (event.type() == ME_CONTROLLER) {
                controllers[event.controller()].push_back(event.value());
            }
        }
    }
    EXPECT_LT(starts.at(C3), starts.at(E4));
    EXPECT_LT(starts.at(E4), starts.at(C5));
    EXPECT_LT(starts.at(C5), 480);
    EXPECT_EQ(controllers[CTRL_SOSTENUTO], std::vector<int>({ 127, 0 }));
    EXPECT_EQ(controllers[CTRL_SUSTAIN], std::vector<int>({ 127, 0 }));
    EXPECT_EQ(controllers[CTRL_SOFT_PEDAL], std::vector<int>({ 127, 0 }));
}

TEST_F(Engraving_HiddenLayersTests, slurWhoseLastNoteIsDeleted)
{
    click(Fraction(0, 1), C5, DurationType::V_WHOLE);
    for (int i = 0; i < 3; ++i) {
        click(Fraction(i, 4), E4, DurationType::V_QUARTER);
    }
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    Slur* slur = score->addSlur(noteAt(Fraction(0, 1), E4)->chord(), noteAt(Fraction(1, 2), E4)->chord(), nullptr);
    score->endCmd();
    checkSlurs();

    // The long note still sounds, so nothing is left at that place: the slur ends at the note before it
    remove(noteAt(Fraction(1, 2), E4));
    checkSlurs();
    EXPECT_EQ(slur->endElement(), noteAt(Fraction(1, 4), E4)->chord());
    checkSaveAndOpen(u"28-shorter-slur");
    remove(noteAt(Fraction(1, 4), E4));
    EXPECT_TRUE(score->spannerMap().map().empty()); // it has only its first note left

    score->undoRedo(true, nullptr);
    score->undoRedo(true, nullptr);
    ASSERT_EQ(score->spannerMap().map().size(), 1u);
    EXPECT_EQ(slur->endElement(), noteAt(Fraction(1, 2), E4)->chord());
    checkSlurs();
}

TEST_F(Engraving_HiddenLayersTests, linesOnBothStavesPlay)
{
    for (int i = 0; i < 4; ++i) {
        click(Fraction(i, 4), E4, DurationType::V_QUARTER);
        click(Fraction(i, 4), C3, DurationType::V_QUARTER, 1);
    }
    const std::vector<Sound> plain = play();
    auto addSlur = [this](int pitch, staff_idx_t staffIdx) {
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->addSlur(noteAt(Fraction(0, 1), pitch, staffIdx)->chord(), noteAt(Fraction(3, 4), pitch, staffIdx)->chord(), nullptr);
        score->endCmd();
    };
    addSlur(E4, 0);
    const std::vector<Sound> one = play();
    EXPECT_GT(soundOf(one, E4).length, soundOf(plain, E4).length);
    EXPECT_EQ(soundOf(one, C3), soundOf(plain, C3));
    addSlur(C3, 1);
    const std::vector<Sound> both = play();
    EXPECT_EQ(soundOf(both, E4), soundOf(one, E4));
    EXPECT_GT(soundOf(both, C3).length, soundOf(plain, C3).length);
}

TEST_F(Engraving_HiddenLayersTests, trillLineOverAHeldNote)
{
    click(Fraction(0, 1), E4, DurationType::V_WHOLE);
    click(Fraction(0, 1), C5, DurationType::V_HALF);
    click(Fraction(1, 2), C5, DurationType::V_HALF);
    const std::vector<Sound> plain = play();
    Trill* trill = Factory::createTrill(score->dummy());
    score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
    score->cmdAddSpanner(trill, 0, score->tick2segment(Fraction(0, 1), true, SegmentType::ChordRest),
                         score->tick2segment(Fraction(1, 1), true, SegmentType::ChordRest));
    score->endCmd();
    EXPECT_EQ(trill->startElement(), noteAt(Fraction(0, 1), C5)->chord());
    const std::vector<Sound> trilled = play();
    EXPECT_GT(trilled.size(), plain.size() + 4);
    EXPECT_EQ(soundOf(trilled, E4), soundOf(plain, E4)); // the held note is not trilled
    EXPECT_LT(soundOf(trilled, C5).length, 300);
}

TEST_F(Engraving_HiddenLayersTests, longerNoteThatIsTied)
{
    // Three quarters from the last beat on: over the barline
    click(Fraction(0, 1), C5, dotted(DurationType::V_HALF));
    click(Fraction(3, 4), E4, dotted(DurationType::V_HALF));
    Note* first = noteAt(Fraction(3, 4), E4);
    ASSERT_TRUE(first && first->tieFor());
    ASSERT_EQ(notes().size(), 3u);
    setLength(first, DurationType::V_WHOLE);
    // Still one sound: the rest of the note is replaced, not kept as a next note
    EXPECT_EQ(notes(), (std::multiset<std::string> { noteText(Fraction(0, 1), 0, Fraction(3, 4), C5),
                                                     noteText(Fraction(3, 4), 0, Fraction(1, 4), E4),
                                                     noteText(Fraction(1, 1), 0, Fraction(3, 4), E4) }));
    EXPECT_EQ(struckNotes(), 2u);
    checkTies();
    EXPECT_NEAR(soundOf(play(), E4).length, 2000, 110);
    checkSaveAndOpen(u"29-longer-tied-note");
}

//! Marks that MuseScore shows but does not play
TEST_F(Engraving_HiddenLayersTests, stressAndUnstress)
{
    click(Fraction(0, 1), C4, DurationType::V_WHOLE);
    click(Fraction(0, 1), C5, DurationType::V_QUARTER);
    Note* note = noteAt(Fraction(0, 1), C5);
    const Sound plain = soundOf(play(), C5);

    auto with = [&](std::vector<SymId> symbols) {
        for (SymId symbol : symbols) {
            Articulation* a = Factory::createArticulation(score->dummy()->chord());
            a->setSymId(symbol);
            drop(a, note);
        }
        const std::vector<Sound> sounds = play();
        EXPECT_EQ(soundOf(sounds, C4).loudest, plain.loudest); // the notes around it stay as they are
        while (!note->chord()->articulations().empty()) {
            remove(note->chord()->articulations().back());
        }
        return soundOf(sounds, C5);
    };
    // One level is a step like the one from mf to f. An accent is two.
    const int level = muse::mpe::DYNAMIC_LEVEL_STEP;
    EXPECT_EQ(with({ SymId::articAccentAbove }).loudest, plain.loudest + 2 * level);
    EXPECT_EQ(with({ SymId::articStressAbove }).loudest, plain.loudest + level);
    EXPECT_EQ(with({ SymId::articStressBelow }).loudest, plain.loudest + level);
    EXPECT_EQ(with({ SymId::articUnstressAbove }).loudest, plain.loudest - level);
    EXPECT_EQ(with({ SymId::articUnstressBelow }).loudest, plain.loudest - level);
    EXPECT_EQ(with({ SymId::articStressAbove }).length, plain.length);
    EXPECT_EQ(with({ SymId::articUnstressAbove }).length, plain.length);
    // Together with a staccato dot
    EXPECT_EQ(with({ SymId::articStressAbove, SymId::articStaccatoAbove }).loudest, plain.loudest + level);
    EXPECT_LT(with({ SymId::articStressAbove, SymId::articStaccatoAbove }).length, plain.length);
    EXPECT_EQ(with({ SymId::articUnstressAbove, SymId::articStaccatoAbove }).loudest, plain.loudest - level);
}

TEST_F(Engraving_HiddenLayersTests, ornamentsFitTheirNote)
{
    // The pitches in the order in which they are played, and how long each one is, in shares of the note
    auto played = [this](SymId symbol, int pitch, const TDuration& duration) {
        click(Fraction(0, 1), pitch, duration);
        Note* note = noteAt(Fraction(0, 1), pitch);
        Ornament* o = Factory::createOrnament(score->dummy()->chord());
        o->setSymId(symbol);
        drop(o, note);
        const std::vector<Sound> sounds = play();
        remove(note);
        return sounds;
    };
    auto pitches = [](const std::vector<Sound>& sounds, size_t count) {
        std::vector<int> result;
        for (size_t i = 0; i < std::min(sounds.size(), count); ++i) {
            result.push_back(sounds[i].pitch);
        }
        return result;
    };
    using Pitches = std::vector<int>;

    // The slide: from a third below, in the scale, on the beat
    std::vector<Sound> slide = played(SymId::ornamentPrecompSlide, C5, DurationType::V_HALF);
    EXPECT_EQ(pitches(slide, 9), (Pitches { 69, 71, 72 }));
    EXPECT_EQ(slide.front().start, 0);
    EXPECT_NEAR(slide.back().start, 125, 2);
    EXPECT_EQ(pitches(played(SymId::ornamentPrecompSlide, E4, DurationType::V_HALF), 9), (Pitches { 60, 62, 64 }));
    EXPECT_EQ(pitches(played(SymId::ornamentPrecompSlide, C5, DurationType::V_16TH), 9), (Pitches { 69, 71, 72 }));

    // The mordent with upper prefix: the note above is held, then a trill
    const std::vector<Sound> trill = played(SymId::ornamentPrecompMordentUpperPrefix, C5, DurationType::V_HALF);
    EXPECT_EQ(pitches(trill, 6), (Pitches { 74, 72, 74, 72, 74, 72 }));
    EXPECT_NEAR(trill[0].length, 375, 10);
    EXPECT_LT(trill[2].length, 125);
    EXPECT_EQ(trill.back().pitch, C5);

    // Two that start in the same way, and one that ends with a held note
    const std::vector<Sound> down = played(SymId::ornamentDownMordent, C5, DurationType::V_HALF);
    EXPECT_EQ(pitches(down, 3), (Pitches { 74, 72, 74 }));
    EXPECT_NEAR(down[0].length, 375, 10);
    EXPECT_EQ(pitches(played(SymId::ornamentLinePrall, C5, DurationType::V_HALF), 3), (Pitches { 76, 74, 72 }));
    EXPECT_EQ(pitches(played(SymId::ornamentLinePrall, E4, DurationType::V_HALF), 3), (Pitches { 67, 65, 64 }));
    const std::vector<Sound> prallDown = played(SymId::ornamentPrallDown, C5, DurationType::V_WHOLE);
    EXPECT_EQ(prallDown.back().pitch, C5);
    EXPECT_NEAR(prallDown.back().length, 375, 10);
    EXPECT_EQ(prallDown[prallDown.size() - 2].pitch, 71);

    // On a note of any length: one note after the other, up to the end of the written note and no further
    const std::vector<SymId> all = {
        SymId::ornamentTrill, SymId::ornamentTurn, SymId::ornamentTurnInverted, SymId::ornamentTurnSlash, SymId::ornamentMordent,
        SymId::ornamentShortTrill, SymId::ornamentTremblement, SymId::ornamentPrallMordent, SymId::ornamentLinePrall,
        SymId::ornamentUpPrall, SymId::ornamentUpMordent, SymId::ornamentDownMordent, SymId::ornamentPrallDown,
        SymId::ornamentPrallUp, SymId::ornamentPrecompMordentUpperPrefix, SymId::ornamentPrecompSlide
    };
    const std::vector<std::pair<TDuration, int> > durations = {
        { DurationType::V_WHOLE, 2000 }, { dotted(DurationType::V_HALF), 1500 }, { DurationType::V_HALF, 1000 },
        { dotted(DurationType::V_QUARTER), 750 }, { DurationType::V_QUARTER, 500 }, { dotted(DurationType::V_EIGHTH), 375 },
        { DurationType::V_EIGHTH, 250 }, { dotted(DurationType::V_16TH), 187 }, { DurationType::V_16TH, 125 },
        { DurationType::V_32ND, 62 }, { DurationType::V_64TH, 31 }
    };
    for (SymId symbol : all) {
        for (const auto& [duration, length] : durations) {
            const std::vector<Sound> sounds = played(symbol, C5, duration);
            const std::string where = SymNames::nameForSymId(symbol).ascii() + (" for " + std::to_string(length));
            ASSERT_FALSE(sounds.empty()) << where;
            EXPECT_EQ(sounds.front().start, 0) << where;
            for (size_t i = 0; i < sounds.size(); ++i) {
                const int next = i + 1 < sounds.size() ? sounds[i + 1].start : length;
                EXPECT_GT(sounds[i].length, 10) << where;
                EXPECT_LE(sounds[i].end(), next + 1) << where;
                EXPECT_GE(sounds[i].end(), next - length / 10 - 2) << where;
                if (i > 0) {
                    EXPECT_NE(sounds[i].pitch, sounds[i - 1].pitch) << where;
                }
            }
            if (length >= 250) {
                EXPECT_GT(sounds.size(), 1u) << where;
            }
        }
    }
}

TEST_F(Engraving_HiddenLayersTests, randomMarkings)
{
    std::mt19937 random(static_cast<unsigned int>(GTEST_FLAG_GET(random_seed)) + 2);
    auto pick = [&random](int count) { return int(random() % count); };
    const std::vector<TDuration> lengths {
        DurationType::V_WHOLE, DurationType::V_HALF, DurationType::V_QUARTER, DurationType::V_QUARTER, DurationType::V_EIGHTH
    };
    const std::vector<DynamicType> dynamics { DynamicType::PP, DynamicType::P, DynamicType::F, DynamicType::FZ, DynamicType::SFZ,
                                              DynamicType::FP };
    const std::vector<SymId> symbols { SymId::articAccentAbove, SymId::articStaccatoAbove, SymId::articTenutoAbove };
    const std::vector<SymId> ornaments { SymId::ornamentTrill, SymId::ornamentTurn, SymId::ornamentMordent };
    const std::vector<int> pitches { E4, F4, G4, 69, C5 };
    PlaybackModel live(muse::modularity::globalCtx());
    const std::vector<Sound> silence = play(live);

    auto allNotes = [this]() {
        std::vector<Note*> all;
        for (Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (s->cr(track) && s->cr(track)->isChord()) {
                    const std::vector<Note*>& chordNotes = toChord(s->cr(track))->notes();
                    all.insert(all.end(), chordNotes.begin(), chordNotes.end());
                }
            }
        }
        return all;
    };
    auto allMarkings = [this]() {
        std::vector<EngravingItem*> all;
        for (const auto& pair : score->spannerMap().map()) {
            all.push_back(pair.second);
        }
        for (Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            all.insert(all.end(), s->annotations().begin(), s->annotations().end());
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                if (s->cr(track) && s->cr(track)->isChord()) {
                    const Chord* chord = toChord(s->cr(track));
                    all.insert(all.end(), chord->articulations().begin(), chord->articulations().end());
                    if (chord->arpeggio()) {
                        all.push_back(chord->arpeggio());
                    }
                }
            }
        }
        return all;
    };

    auto hasThere = [](const Note* note, ElementType type) {
        const std::vector<EngravingItem*>& there = note->chord()->segment()->annotations();
        return std::any_of(there.begin(), there.end(), [type](const EngravingItem* e) { return e->type() == type; });
    };

    auto hasLine = [this](ElementType type, staff_idx_t staffIdx, const Fraction& from, const Fraction& to) {
        for (const auto& pair : score->spannerMap().map()) {
            const Spanner* line = pair.second;
            if (line->type() == type && line->staffIdx() == staffIdx && line->tick2() >= from && line->tick() <= to) {
                return true;
            }
        }
        return false;
    };

    for (int i = 0; i < 150; ++i) {
        std::vector<Note*> all = allNotes();
        const staff_idx_t staffIdx = pick(2);
        Note* note = all.empty() ? nullptr : all[pick(int(all.size()))];
        const int what = note ? pick(14) : 0;
        switch (what) {
        default:
            click(Fraction(pick(8), 4), pitches[pick(int(pitches.size()))] - (staffIdx ? 12 : 0), lengths[pick(int(lengths.size()))], staffIdx);
            break;
        case 5:
            setLength(note, lengths[pick(int(lengths.size()))]);
            break;
        case 6:
            remove(note);
            break;
        case 7: {
            // No contradictions: which of two dynamics in one place counts is not defined
            if (hasThere(note, ElementType::DYNAMIC)) {
                break;
            }
            Dynamic* dynamic = addDynamic(dynamics[pick(int(dynamics.size()))], note);
            if (pick(2)) {
                score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
                dynamic->undoChangeProperty(Pid::VOICE_ASSIGNMENT, VoiceAssignment::ALL_VOICE_IN_INSTRUMENT);
                score->endCmd();
            }
            break;
        }
        case 8: {
            Articulation* a = pick(2) ? Factory::createArticulation(score->dummy()->chord())
                              : Factory::createOrnament(score->dummy()->chord());
            a->setSymId(a->isOrnament() ? ornaments[pick(3)] : symbols[pick(3)]);
            drop(a, note);
            break;
        }
        case 9: {
            Arpeggio* arpeggio = addArpeggio(note, ArpeggioType(pick(3)));
            if (arpeggio && pick(2)) {
                moveArpeggioEnd(arpeggio, Grip::END, pick(3) ? AnchorRebaseDirection::DOWN : AnchorRebaseDirection::UP);
            }
            break;
        }
        case 10: {
            const Fraction from(pick(4), 4);
            Pedal* pedal = Factory::createPedal(score->dummy());
            if (pick(2)) {
                pedal->setSostenutoText();
            }
            // The app only starts lines where something starts
            const Segment* segment = score->tick2leftSegment(from, false, SegmentType::ChordRest);
            const Fraction to = segment->tick() + Fraction(1 + pick(4), 4);
            if (hasLine(ElementType::PEDAL, staffIdx, segment->tick(), to)) {
                delete pedal;
                break;
            }
            addLine(pedal, segment->tick(), to, staffIdx);
            break;
        }
        case 11: {
            if (hasThere(note, ElementType::PLAYTECH_ANNOTATION)) {
                break;
            }
            const PlayingTechniqueType type = pick(2) ? PlayingTechniqueType::UnaCorda : PlayingTechniqueType::TreCorde;
            PlayTechAnnotation* text = Factory::createPlayTechAnnotation(score->dummy()->segment(), type, TextStyleType::STAFF);
            text->setXmlText(u"text");
            drop(text, note);
            break;
        }
        case 12:
            score->select(note);
            score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
            if (pick(2)) {
                if (!hasLine(ElementType::SLUR, note->staffIdx(), note->tick(), Fraction(2, 1))) {
                    score->addSlur(note->chord(), nullptr, nullptr);
                }
            } else if (!hasLine(ElementType::HAIRPIN, note->staffIdx(), note->tick(), Fraction(2, 1))) {
                score->addHairpins(pick(2) ? HairpinType::CRESC_HAIRPIN : HairpinType::DIM_HAIRPIN);
            }
            score->endCmd();
            break;
        case 13: {
            const std::vector<EngravingItem*> markings = allMarkings();
            if (!markings.empty()) {
                remove(markings[pick(int(markings.size()))]);
            }
            break;
        }
        }
        checkRestRule();
        checkSlurs();
        checkTies();
        ASSERT_FALSE(HasFailure()) << "after change " << i << " of kind " << what;
        ASSERT_EQ(difference(play(live), play()), "") << "after change " << i << " of kind " << what;
    }
    checkSaveAndOpen(u"26-random-markings");
    ScoreRW::saveScore(score, u"27-random-markings.mscx");
    MasterScore* opened = open(u"27-random-markings.mscx");
    ASSERT_TRUE(opened);
    PlaybackModel model(muse::modularity::globalCtx());
    const std::vector<Sound> full = play();
    const std::vector<Sound> reopened = play(model, opened);
    EXPECT_EQ(difference(reopened, full), "");
    delete opened;

    while (score->undoStack()->canUndo()) {
        score->undoRedo(true, nullptr);
    }
    EXPECT_EQ(difference(play(live), silence), "");
    while (score->undoStack()->canRedo()) {
        score->undoRedo(false, nullptr);
    }
    EXPECT_EQ(difference(play(), full), "");
    EXPECT_EQ(difference(play(live), full), "");
}

//! Raising notes lays out only a part of the score again. What is not changed has to stay where it is.
TEST_F(Engraving_HiddenLayersTests, bracketsStayWhenNotesBeforeAreRaised)
{
    static constexpr int A2 = 45;
    static constexpr int A1 = 33;
    static constexpr int D2 = 38;
    static constexpr int E2 = 40;
    const Fraction quarter(1, 4);

    // Four measures with a pedal line under each. The last two end with a triplet under an octave, whose first rest does not show.
    for (int i = 0; i < 16; ++i) {
        const Fraction tick = quarter * i;
        const bool overTriplet = i >= 8 && i % 4 == 3;
        click(tick, C5, DurationType::V_QUARTER);
        click(tick, A2, overTriplet ? DurationType::V_EIGHTH : DurationType::V_QUARTER, 1);
        click(tick, A1, overTriplet ? DurationType::V_EIGHTH : DurationType::V_QUARTER, 1);
        if (overTriplet) {
            cursorTo(tick, 1);
            typeTuplet(Fraction(3, 2), DurationType::V_QUARTER);
            typeRest(DurationType::V_EIGHTH);
            type(D2, DurationType::V_EIGHTH);
            type(E2, DurationType::V_EIGHTH);
            setLength(noteAt(tick, A2, 1), DurationType::V_QUARTER);
            score->inputState().setNoteEntryMode(true);
        }
    }
    for (int i = 0; i < 4; ++i) {
        addLine(Factory::createPedal(score->dummy()), Fraction(i, 1), Fraction(i + 1, 1), 1);
    }
    ASSERT_EQ(shownNumbers(score).size(), 2u);
    ASSERT_TRUE(shownNumbers(score)[0]->elements().front()->isRest());
    score->inputState().setNoteEntryMode(false);

    // The brackets, the pedal lines, and the rests that do not show
    auto heights = [this]() {
        std::vector<double> result;
        for (const Tuplet* t : shownNumbers(score)) {
            result.push_back(t->y() + t->p1().y());
            result.push_back(t->y() + t->p2().y());
            result.push_back(t->elements().front()->y());
        }
        for (const auto& [tick, spanner] : score->spanner()) {
            result.push_back(spanner->frontSegment()->y());
        }
        return result;
    };

    score->doLayout();
    const std::vector<double> before = heights();
    for (int i = 0; i < 24; ++i) {
        score->select(noteAt(quarter * (i % 8), C5 + i / 8));
        score->startCmd(TranslatableString::untranslatable("Hidden layers tests"));
        score->upDown(true, UpDownMode::CHROMATIC);
        score->endCmd();
        const std::vector<double> after = heights();
        ASSERT_EQ(after.size(), before.size());
        for (size_t j = 0; j < after.size(); ++j) {
            ASSERT_NEAR(after[j], before[j], 0.1 * score->style().spatium()) << "place " << j << " after raising " << i + 1 << " notes";
        }
    }
}
