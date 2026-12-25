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

#include "hiddenlayers.h"

#include <algorithm>
#include <set>

#include "arpeggio.h"
#include "beam.h"
#include "chord.h"
#include "factory.h"
#include "masterscore.h"
#include "measure.h"
#include "mscore.h"
#include "note.h"
#include "part.h"
#include "pedal.h"
#include "rest.h"
#include "score.h"
#include "segment.h"
#include "select.h"
#include "slur.h"
#include "staff.h"
#include "text.h"
#include "tie.h"
#include "tremolotwochord.h"
#include "tuplet.h"
#include "utils.h"

#include "../editing/editchord.h"
#include "../editing/editspanner.h"

using namespace mu::engraving;

namespace mu::engraving::hiddenlayers {
namespace {
struct Span {
    Fraction from;
    Fraction to;
};

bool isVisible(const Chord* chord)
{
    for (const Note* note : chord->notes()) {
        if (note->visible()) {
            return true;
        }
    }
    return false;
}

bool isRealBeam(const Beam* beam)
{
    // Beams with one chord are removed later
    return beam && beam->elements().size() > 1;
}

//! The other visible chords shown on the chord's staff that sound at some point while it does
std::vector<const Chord*> partners(const Chord* chord)
{
    std::vector<const Chord*> result;
    const Measure* measure = chord->measure();
    if (!measure || !chord->segment() || chord->isGrace()) {
        return result;
    }

    const staff_idx_t staffIdx = chord->vStaffIdx();
    const track_idx_t strack = chord->part() ? chord->part()->startTrack() : staff2track(staffIdx);
    const track_idx_t etrack = chord->part() ? chord->part()->endTrack() : strack + VOICES;
    const Fraction from = chord->tick();
    const Fraction to = chord->endTick();

    for (const Segment* s = measure->first(SegmentType::ChordRest); s && s->tick() < to; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < etrack; ++track) {
            const EngravingItem* e = s->element(track);
            if (!e || e == chord || !e->isChord()) {
                continue;
            }
            const Chord* other = toChord(e);
            if (other->vStaffIdx() != staffIdx || other->endTick() <= from || !isVisible(other)) {
                continue;
            }
            if (isRealBeam(chord->beam()) && other->beam() == chord->beam()) {
                continue;
            }
            result.push_back(other);
        }
    }
    return result;
}

std::vector<const Chord*> startingWith(const Chord* chord, const std::vector<const Chord*>& others)
{
    std::vector<const Chord*> result;
    std::copy_if(others.begin(), others.end(), std::back_inserter(result),
                 [chord](const Chord* other) { return other->tick() == chord->tick(); });
    return result;
}

bool isHigher(const Chord* a, const Chord* b)
{
    const int pitchA = a->upNote()->pitch() + a->downNote()->pitch();
    const int pitchB = b->upNote()->pitch() + b->downNote()->pitch();
    return pitchA != pitchB ? pitchA > pitchB : a->track() < b->track();
}

Side opposite(Side s)
{
    return s == Side::UP ? Side::DOWN : s == Side::DOWN ? Side::UP : Side::NONE;
}

Side fromDirection(DirectionV direction)
{
    return direction == DirectionV::UP ? Side::UP : direction == DirectionV::DOWN ? Side::DOWN : Side::NONE;
}

//! Stem direction set by hand, for a chord or the beam it is in
Side sideByHand(const Chord* chord)
{
    if (!isRealBeam(chord->beam())) {
        return fromDirection(chord->stemDirection());
    }
    if (chord->beam()->direction() != DirectionV::AUTO) {
        return fromDirection(chord->beam()->direction());
    }
    const Chord* custom = chord->beam()->findChordWithCustomStemDirection();
    return custom ? fromDirection(custom->stemDirection()) : Side::NONE;
}

bool isBeamable(const ChordRest* cr)
{
    return cr->isChord() && cr->durationType().hooks() > 0;
}

std::vector<Span> merged(std::vector<Span> all)
{
    std::sort(all.begin(), all.end(), [](const Span& a, const Span& b) { return a.from < b.from; });

    std::vector<Span> spans;
    for (const Span& span : all) {
        if (!spans.empty() && span.from <= spans.back().to) {
            spans.back().to = std::max(spans.back().to, span.to);
        } else {
            spans.push_back(span);
        }
    }
    return spans;
}

//! The times when notes sound on a staff, joined where they touch or overlap.
//! A chord moved to another staff counts on both: the staff it belongs to and the staff it is shown on.
std::vector<Span> soundingSpans(const Measure* measure, staff_idx_t staffIdx)
{
    std::vector<Span> all;
    const track_idx_t strack = staff2track(staffIdx);
    const Part* part = measure->score()->staff(staffIdx)->part();
    for (const Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = part->startTrack(); track < part->endTrack(); ++track) {
            const EngravingItem* e = s->element(track);
            if (!e || !e->isChord()) {
                continue;
            }
            const Chord* chord = toChord(e);
            if (track >= strack && track < strack + VOICES) {
                all.push_back({ s->tick(), chord->endTick() });
            } else if (chord->vStaffIdx() == staffIdx) {
                // The rest between two notes of a tuplet could not be written on the other staff
                const Tuplet* tuplet = chord->topTuplet();
                all.push_back(tuplet ? Span { tuplet->tick(), tuplet->endTick() } : Span { s->tick(), chord->endTick() });
            }
        }
    }
    return merged(std::move(all));
}

bool contains(const std::vector<Span>& spans, const Fraction& from, const Fraction& to)
{
    return std::any_of(spans.begin(), spans.end(), [&](const Span& s) { return s.from <= from && to <= s.to; });
}

bool touches(const std::vector<Span>& spans, const Fraction& from, const Fraction& to)
{
    return std::any_of(spans.begin(), spans.end(), [&](const Span& s) { return s.from < to && from < s.to; });
}

void replaceGap(Rest* rest, bool gap)
{
    if (rest->isGap() == gap) {
        return;
    }
    for (EngravingObject* linked : rest->linkList()) {
        rest->score()->undo(new ChangeRestGap(toRest(linked), gap));
    }
}
}

bool enabled()
{
    return MScore::hiddenLayers;
}

bool appliesTo(const Score* score, staff_idx_t staffIdx, const Fraction& tick)
{
    const Staff* staff = enabled() ? score->staff(staffIdx) : nullptr;
    return staff && !staff->isDrumStaff(tick) && !staff->isTabStaff(tick);
}

//---------------------------------------------------------
//   Layout
//---------------------------------------------------------

Side side(const Beam* beam)
{
    // Compare every note of the beam with the notes sounding with it. Two beams that start together
    // always come out opposite, because each comparison counts once for each of them.
    int together = 0;
    int overlapping = 0;
    Side firstTogether = Side::NONE;
    Side firstOverlapping = Side::NONE;

    for (const ChordRest* cr : beam->elements()) {
        if (!cr->isChord()) {
            continue;
        }
        const Chord* chord = toChord(cr);
        for (const Chord* other : partners(chord)) {
            const Side s = isHigher(chord, other) ? Side::UP : Side::DOWN;
            const int vote = s == Side::UP ? 1 : -1;
            if (other->tick() == chord->tick()) {
                const Side byHand = sideByHand(other);
                if (byHand != Side::NONE) {
                    return opposite(byHand);
                }
                together += vote;
                firstTogether = firstTogether == Side::NONE ? s : firstTogether;
            } else {
                overlapping += vote;
                firstOverlapping = firstOverlapping == Side::NONE ? s : firstOverlapping;
            }
        }
    }

    if (firstTogether != Side::NONE) {
        return together == 0 ? firstTogether : together > 0 ? Side::UP : Side::DOWN;
    }
    return overlapping == 0 ? firstOverlapping : overlapping > 0 ? Side::UP : Side::DOWN;
}

Side side(const Chord* chord)
{
    const std::vector<const Chord*> all = partners(chord);
    if (all.empty()) {
        return Side::NONE;
    }

    // Notes that start together get opposite stems, so they decide when there are any
    const std::vector<const Chord*> together = startingWith(chord, all);
    if (together.size() == 1) {
        const Chord* other = together.front();
        const Side byHand = sideByHand(other);
        if (byHand != Side::NONE) {
            return opposite(byHand);
        }
        if (isRealBeam(other->beam())) {
            return opposite(side(other->beam()));
        }
    }

    const std::vector<const Chord*>& others = together.empty() ? all : together;
    const bool highest = std::all_of(others.begin(), others.end(), [chord](const Chord* other) { return isHigher(chord, other); });
    return highest ? Side::UP : Side::DOWN;
}

Side side(const Tuplet* tuplet)
{
    int up = 0;
    bool isUnderNotes = false;
    std::vector<const Tuplet*> all { tuplet };
    for (size_t i = 0; i < all.size(); ++i) {
        for (const DurationElement* e : all[i]->elements()) {
            if (e->isTuplet()) {
                all.push_back(toTuplet(e));
            } else if (e->isChord()) {
                up += toChord(e)->up() ? 1 : -1;
            } else {
                isUnderNotes |= toRest(e)->isGap();
            }
        }
    }
    return up < 0 || (up == 0 && isUnderNotes) ? Side::DOWN : Side::UP;
}

//! Whether two tuplets have the same length and number of notes at the same time, and so have those around them
static bool isSameKind(const Tuplet* a, const Tuplet* b)
{
    for (; a && b; a = a->tuplet(), b = b->tuplet()) {
        if (a->tick() != b->tick() || a->ticks() != b->ticks() || a->ratio() != b->ratio()) {
            return false;
        }
    }
    return !a && !b;
}

std::vector<Tuplet*> tupletsWithOneNumber(Tuplet* tuplet)
{
    const Fraction tick = tuplet->tick();
    if (!enabled() || !tuplet->measure() || !appliesTo(tuplet->score(), tuplet->staffIdx(), tick)) {
        return { tuplet };
    }
    std::vector<Tuplet*> all;
    const track_idx_t strack = staff2track(tuplet->staffIdx());
    const Segment* segment = tuplet->measure()->findSegment(SegmentType::ChordRest, tick);
    for (track_idx_t track = strack; segment && track < strack + VOICES; ++track) {
        for (Tuplet* t = segment->cr(track) ? segment->cr(track)->tuplet() : nullptr; t; t = t->tuplet()) {
            if (isSameKind(t, tuplet) && t->isUp() == tuplet->isUp() && t->vStaffIdx() == tuplet->vStaffIdx()) {
                all.push_back(t);
            }
        }
    }
    if (!muse::contains(all, tuplet)) {
        return { tuplet };
    }
    // The number goes with the one that has notes at both ends, if there is one: a beam can take the place of its bracket
    std::stable_partition(all.begin(), all.end(), [](const Tuplet* t) {
        return !t->elements().empty() && t->elements().front()->isChord() && t->elements().back()->isChord();
    });
    return all;
}

bool isLower(const ChordRest* cr)
{
    if (!enabled()) {
        return isDownVoice(cr->voice());
    }
    return cr->isChord() && !toChord(cr)->up() && !partners(toChord(cr)).empty();
}

bool hasOverlap(const Measure* measure, staff_idx_t staffIdx, const Fraction& tick, const Fraction& ticks, bool considerInvisible)
{
    const track_idx_t strack = staff2track(staffIdx);
    const Fraction etick = tick + ticks;
    Fraction soundingUntil(0, 1);

    for (const Segment* s = measure->first(SegmentType::ChordRest); s && s->tick() < etick; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            const EngravingItem* e = s->element(track);
            if (!e || !e->isChord() || toChord(e)->endTick() <= tick || !(considerInvisible || isVisible(toChord(e)))) {
                continue;
            }
            if (std::max(s->tick(), tick) < soundingUntil) {
                return true;
            }
            soundingUntil = std::max(soundingUntil, toChord(e)->endTick());
        }
    }
    return false;
}

std::vector<std::vector<ChordRest*> > beamStreams(const Measure* measure, staff_idx_t staffIdx)
{
    struct Node {
        ChordRest* cr = nullptr;
        int prev = -1;
        int next = -1;
    };
    std::vector<Node> nodes;

    const track_idx_t strack = staff2track(staffIdx);
    for (const Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            ChordRest* cr = s->cr(track);
            if (cr && !(cr->isRest() && toRest(cr)->isGap())) {
                nodes.push_back({ cr });
            }
        }
    }

    auto link = [&nodes](int from, int to) {
        nodes[from].next = to;
        nodes[to].prev = from;
    };
    const int count = static_cast<int>(nodes.size());

    // 1. Notes the user joined: the layer of the note before was stored with the join
    for (int i = 0; i < count; ++i) {
        const ChordRest* cr = nodes[i].cr;
        if (cr->beamFromLayer() < 0 || cr->beamMode() == BeamMode::AUTO) {
            continue;
        }
        for (int j = i - 1; j >= 0; --j) {
            if (int(nodes[j].cr->voice()) == cr->beamFromLayer() && nodes[j].cr->tick() < cr->tick()) {
                if (nodes[j].next < 0) {
                    link(j, i);
                }
                break;
            }
        }
    }

    auto previousInLayer = [&nodes](int i) {
        for (int j = i - 1; j >= 0; --j) {
            if (nodes[j].cr->track() == nodes[i].cr->track()) {
                return j;
            }
        }
        return -1;
    };

    // 2. Notes that directly follow each other: the pairs nearest in pitch first.
    // The layer only decides between equals, because it depends on the order the notes were entered in.
    struct Pair {
        int from = 0;
        int to = 0;
        int distance = 0;
        bool sameLayer = false;
    };
    std::vector<Pair> pairs;
    for (int i = 0; i < count; ++i) {
        const ChordRest* cr = nodes[i].cr;
        for (int j = 0; j < i && isBeamable(cr); ++j) {
            const ChordRest* before = nodes[j].cr;
            if (isBeamable(before) && before->endTick() == cr->tick()) {
                const int distance = std::abs(toChord(before)->upNote()->pitch() - toChord(cr)->upNote()->pitch());
                pairs.push_back({ j, i, distance, before->track() == cr->track() });
            }
        }
    }
    std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.sameLayer && !b.sameLayer;
    });
    for (const Pair& pair : pairs) {
        if (nodes[pair.from].next < 0 && nodes[pair.to].prev < 0) {
            link(pair.from, pair.to);
        }
    }

    // 3. Beams set by hand that start from a rest, or go on over one. The rest can be in any layer.
    for (int i = 0; i < count; ++i) {
        const ChordRest* cr = nodes[i].cr;
        const BeamMode mode = cr->beamMode();
        if (nodes[i].prev >= 0 || mode == BeamMode::AUTO || mode == BeamMode::NONE || mode == BeamMode::BEGIN) {
            continue;
        }
        for (int j = i - 1; j >= 0; --j) {
            const ChordRest* before = nodes[j].cr;
            if ((before->isRest() || cr->isRest()) && nodes[j].next < 0 && before->endTick() == cr->tick()) {
                link(j, i);
                break;
            }
        }
    }

    // 4. Anything else that directly follows in the same layer
    for (int i = 0; i < count; ++i) {
        const int j = nodes[i].prev < 0 ? previousInLayer(i) : -1;
        if (j >= 0 && nodes[j].next < 0 && nodes[j].cr->endTick() == nodes[i].cr->tick()) {
            link(j, i);
        }
    }

    // 5. After a hole in the same layer: only matters to beams set by hand
    for (int i = 0; i < count; ++i) {
        const int j = nodes[i].prev < 0 ? previousInLayer(i) : -1;
        if (j >= 0 && nodes[j].next < 0) {
            link(j, i);
        }
    }

    std::vector<std::vector<ChordRest*> > streams;
    for (int i = 0; i < count; ++i) {
        if (nodes[i].prev >= 0) {
            continue;
        }
        std::vector<ChordRest*> stream;
        for (int j = i; j >= 0; j = nodes[j].next) {
            stream.push_back(nodes[j].cr);
        }
        streams.push_back(std::move(stream));
    }
    return streams;
}

//---------------------------------------------------------
//   Note entry
//---------------------------------------------------------

bool isSounding(const Measure* measure, staff_idx_t staffIdx, const Fraction& tick)
{
    const std::vector<Span> spans = soundingSpans(measure, staffIdx);
    return std::any_of(spans.begin(), spans.end(), [&](const Span& s) { return s.from <= tick && tick < s.to; });
}

std::vector<Fraction> inputTicks(const Measure* measure, staff_idx_t staffIdx, const Fraction& snap)
{
    std::vector<Fraction> ticks;
    const std::vector<Span> spans = soundingSpans(measure, staffIdx);
    const track_idx_t strack = staff2track(staffIdx);

    for (const Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            const ChordRest* cr = s->cr(track);
            if (!cr || (cr->isRest() && toRest(cr)->isGap())) {
                continue;
            }
            ticks.push_back(cr->tick());
            if (cr->isChord() && cr->endTick() < measure->endTick()) {
                ticks.push_back(cr->endTick());
            }
        }
    }

    // Splitting a rest gives positions counted from the start of the measure
    if (snap > Fraction(0, 1)) {
        for (Fraction t = measure->tick(); t < measure->endTick(); t += snap) {
            if (std::any_of(spans.begin(), spans.end(), [&](const Span& s) { return s.from <= t && t < s.to; })) {
                ticks.push_back(t);
            }
        }
    }

    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    return ticks;
}

Segment* segmentAtOrBefore(const Measure* measure, const Fraction& tick)
{
    Segment* result = nullptr;
    for (Segment* s = measure->first(SegmentType::ChordRest); s && s->tick() <= tick; s = s->next(SegmentType::ChordRest)) {
        result = s;
    }
    return result;
}

double tickX(const Measure* measure, const Fraction& tick)
{
    const Segment* before = segmentAtOrBefore(measure, tick);
    if (!before || before->tick() == tick) {
        return before ? before->x() : 0.0;
    }
    const Segment* after = before->next(SegmentType::ChordRest);
    const Fraction endTick = after ? after->tick() : measure->endTick();
    const double endX = after ? after->x() : measure->ldata()->bbox().width();
    const double part = (tick - before->tick()).toDouble() / (endTick - before->tick()).toDouble();
    return before->x() + (endX - before->x()) * part;
}

Chord* chordOfLength(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks)
{
    for (track_idx_t track = staff2track(staffIdx); segment && track < staff2track(staffIdx + 1); ++track) {
        EngravingItem* e = segment->element(track);
        if (e && e->isChord() && toChord(e)->ticks() == ticks) {
            return toChord(e);
        }
    }
    return nullptr;
}

//! Whether the rests of a tuplet have room for a note, so that no other note is in its way
static bool fitsInTuplet(const Segment* segment, track_idx_t track, const Fraction& ticks)
{
    const Tuplet* tuplet = segment->cr(track)->tuplet();
    Fraction room(0, 1);
    for (const Segment* s = segment; s && room < ticks; s = s->next(SegmentType::ChordRest)) {
        const ChordRest* cr = s->cr(track);
        if (!cr) {
            continue;
        }
        if (cr->tuplet() != tuplet || !cr->isRest()) {
            break;
        }
        room += cr->ticks();
    }
    return room >= ticks;
}

bool isTupletTick(const Measure* measure, const Fraction& tick)
{
    const int denominator = (tick - measure->tick()).reduced().denominator();
    return (denominator & (denominator - 1)) != 0;
}

//! Whether no note or tuplet of this layer sounds between these times, apart from the given chords
static bool isFree(const Score* score, track_idx_t track, const Fraction& from, const Fraction& to,
                   const std::vector<const ChordRest*>& except = {})
{
    for (const Measure* m = score->tick2measure(from); m && m->tick() < to; m = m->nextMeasure()) {
        for (const Segment* s = m->first(SegmentType::ChordRest); s && s->tick() < to; s = s->next(SegmentType::ChordRest)) {
            const ChordRest* cr = s->cr(track);
            if (cr && (cr->isChord() || cr->tuplet()) && cr->endTick() > from && !muse::contains(except, cr)) {
                return false;
            }
        }
    }
    return true;
}

//! Whether no note of this layer sounds between these times in the measure, apart from the given one
static bool hasNoNotes(const Measure* measure, track_idx_t track, const Fraction& from, const Fraction& to, const Chord* except = nullptr)
{
    for (const Segment* s = measure->first(SegmentType::ChordRest); s && s->tick() < to; s = s->next(SegmentType::ChordRest)) {
        const ChordRest* cr = s->cr(track);
        if (cr && cr->isChord() && cr != except && cr->endTick() > from) {
            return false;
        }
    }
    return true;
}

//! When a note ends that starts in this tuplet and can go on after it
static Fraction endInTuplet(Tuplet* tuplet, const Fraction& tick, const Fraction& ticks)
{
    const Fraction stretch = tuplet->staff()->timeStretch(tick);
    Fraction end = tick;
    Fraction left = ticks;
    for (Tuplet* t = tuplet; t; t = t->tuplet()) {
        const Fraction room = t->endTick() - end;
        const Fraction length = actualTicks(left, t, stretch);
        if (length <= room) {
            return end + length;
        }
        end += room;
        left -= room / actualTicks(Fraction(1, 1), t, stretch);
    }
    return end + actualTicks(left, nullptr, stretch);
}

//! The first tuplet with a note or rest that starts here
static Tuplet* tupletAt(const Segment* segment, staff_idx_t staffIdx)
{
    for (track_idx_t track = staff2track(staffIdx); segment && track < staff2track(staffIdx + 1); ++track) {
        if (ChordRest* cr = segment->cr(track); cr && cr->tuplet()) {
            return cr->tuplet();
        }
    }
    return nullptr;
}

//! The chord of the same length that starts here, or else rests of a tuplet with room for the length. Or nidx.
static track_idx_t placeOfLength(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks)
{
    track_idx_t place = muse::nidx;
    Fraction length;
    for (track_idx_t track = staff2track(staffIdx); segment && track < staff2track(staffIdx + 1); ++track) {
        const ChordRest* cr = segment->cr(track);
        if (cr && cr->tuplet() && fitsInTuplet(segment, track, ticks)) {
            place = track;
            length = actualTicks(ticks, cr->tuplet(), cr->staff()->timeStretch(cr->tick()));
            break;
        }
    }
    for (track_idx_t track = staff2track(staffIdx); segment && track < staff2track(staffIdx + 1); ++track) {
        const ChordRest* cr = segment->cr(track);
        if (cr && cr->isChord() && cr->ticks() == ticks && (place == muse::nidx || cr->actualTicks() == length)) {
            return track;
        }
    }
    return place;
}

Chord* chordForNewNote(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks)
{
    const track_idx_t track = placeOfLength(segment, staffIdx, ticks);
    ChordRest* cr = track == muse::nidx ? nullptr : segment->cr(track);
    return cr && cr->isChord() ? toChord(cr) : nullptr;
}

track_idx_t trackForNewTupletRest(const Segment* segment, staff_idx_t staffIdx, const Fraction& ticks)
{
    const track_idx_t place = placeOfLength(segment, staffIdx, ticks);
    const Tuplet* tuplet = place == muse::nidx ? tupletAt(segment, staffIdx) : nullptr;
    return tuplet ? tuplet->track() : place;
}

track_idx_t trackForNewNote(const Score* score, staff_idx_t staffIdx, const Fraction& tick, const Fraction& ticks)
{
    const Measure* measure = score->tick2measure(tick);
    if (!measure) {
        return muse::nidx;
    }
    const track_idx_t strack = staff2track(staffIdx);
    const Segment* segment = measure->findSegment(SegmentType::ChordRest, tick);

    // A note of the same length starts here: the new note joins its chord. Or rests of a tuplet are here with room for it.
    if (const track_idx_t place = placeOfLength(segment, staffIdx, ticks); place != muse::nidx) {
        return place;
    }

    if (isTupletTick(measure, tick)) {
        // In the middle of a tuplet, at a time that cannot be written outside of it
        Tuplet* tuplet = tupletAt(segment, staffIdx);
        if (!tuplet) {
            return muse::nidx;
        }
        const Tuplet* top = tuplet;
        while (top->tuplet()) {
            top = top->tuplet();
        }
        const Fraction etick = endInTuplet(tuplet, tick, ticks);
        // The rests of a tuplet are here, and no note is in the way
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            const ChordRest* cr = segment->cr(track);
            if (cr && cr->isRest() && cr->tuplet() && hasNoNotes(measure, track, tick, cr->topTuplet()->endTick())
                && (etick <= cr->topTuplet()->endTick() || isFree(score, track, cr->topTuplet()->endTick(), etick))) {
                return track;
            }
        }
        // Otherwise it needs a tuplet of the same kind in another layer: see addTupletForNewNote()
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            if (isFree(score, track, top->tick(), std::max(etick, top->endTick()))) {
                return track;
            }
        }
        return muse::nidx;
    }

    // Otherwise the first layer with nothing sounding for the whole length of the note
    const Fraction etick = tick + ticks;
    for (track_idx_t track = strack; track < strack + VOICES; ++track) {
        if (isFree(score, track, tick, etick)) {
            return track;
        }
    }
    return muse::nidx;
}

//! Keeps the input cursor at its time while rests in this measure are removed: its segment may have held only one of them
class KeepCursor
{
public:
    explicit KeepCursor(const Measure* measure)
        : m_score(measure->score()), m_tick(m_score->inputState().tick())
    {
        const Segment* segment = m_score->inputState().segment();
        m_isHere = segment && segment->measure() == measure;
    }

    ~KeepCursor()
    {
        if (!m_isHere) {
            return;
        }
        // Setting the segment also resets the last one, which adding to a chord needs
        InputState& is = m_score->inputState();
        Segment* last = is.lastSegment() == is.segment() ? nullptr : is.lastSegment();
        setInputTick(is, m_score, m_tick);
        is.setLastSegment(last ? last : is.segment());
    }

private:
    Score* m_score = nullptr;
    Fraction m_tick;
    bool m_isHere = false;
};

//! Undoable. updateRests() closes what this leaves open.
static void removeRests(const Measure* measure, track_idx_t track, const Fraction& from, const Fraction& to)
{
    for (Segment* s = measure->first(SegmentType::ChordRest); s && s->tick() < to;) {
        Segment* next = s->next(SegmentType::ChordRest);
        ChordRest* rest = s->cr(track);
        if (rest && rest->endTick() > from) {
            measure->score()->undoRemoveElement(rest);
        }
        s = next;
    }
}

//! Undoable. The place in the new layer has to be empty.
static void changeLayer(Chord* chord, track_idx_t track, Tuplet* tuplet = nullptr)
{
    Arpeggio* arpeggio = chord->arpeggio() ? chord->arpeggio() : chord->spanArpeggio();
    const std::vector<Chord*> together = arpeggio ? arpeggio->chords() : std::vector<Chord*>();
    for (EngravingObject* linked : chord->linkList()) {
        Chord* c = toChord(linked);
        Tuplet* t = tuplet && c != chord ? toTuplet(tuplet->findLinkedInStaff(c->staff())) : tuplet;
        c->score()->undo(new ChangeChordLayer(c, staff2track(c->staffIdx(), track2voice(track)), t));
    }
    if (arpeggio) {
        arpeggio->setChords(together);
    }
}

//! Undoable. No note may be in the way in the new layer.
static void moveToLayer(Chord* chord, track_idx_t track)
{
    if (chord->track() == track) {
        return;
    }
    removeRests(chord->measure(), track, chord->tick(), chord->endTick());
    changeLayer(chord, track);
}

//! The rest where this note could be in a tuplet of the same kind in another layer, with room for it until the given time
static Rest* placeInOtherTuplet(const Chord* chord, const Fraction& end)
{
    const track_idx_t strack = staff2track(chord->staffIdx());
    for (track_idx_t track = strack; track < strack + VOICES; ++track) {
        ChordRest* cr = chord->segment()->cr(track);
        if (track != chord->track() && cr && cr->isRest() && isSameKind(cr->tuplet(), chord->tuplet())
            && hasNoNotes(chord->measure(), track, chord->tick(), end, chord)) {
            return toRest(cr);
        }
    }
    return nullptr;
}

//! A tuplet of the same kind in another layer, with rests only. Undoable. Of the tuplets in it, it gets only the one that
//! has the given one, if any.
static void addTupletLike(const Tuplet* original, track_idx_t track, const Tuplet* inner, Tuplet* around = nullptr)
{
    Measure* measure = original->measure();
    Tuplet* tuplet = Factory::copyTuplet(*original);
    tuplet->setParent(measure);
    if (original->number()) {
        Text* number = original->number()->clone(); // with its font
        number->setParent(tuplet);
        tuplet->setNumber(number);
    }
    tuplet->setTrack(track);
    tuplet->setTuplet(around);
    const std::vector<DurationElement*> elements = original->elements();
    for (const DurationElement* e : elements) {
        bool isAround = false;
        for (const Tuplet* t = inner; t; t = t->tuplet()) {
            isAround |= t == e;
        }
        if (isAround) {
            addTupletLike(toTuplet(e), track, inner, tuplet);
            continue;
        }
        Fraction tick = e->tick();
        for (const TDuration& duration : toDurationList(e->ticks(), true)) {
            Rest* rest = Factory::createRest(measure->score()->dummy()->segment());
            rest->setDurationType(duration);
            rest->setTicks(duration.fraction());
            rest->setTrack(track);
            rest->setTuplet(tuplet);
            measure->score()->undoAddCR(rest, measure, tick);
            tick += rest->actualTicks();
        }
    }
}

//! Undoable. The note and the rest change places, each with the tuplet it is in.
static void moveToTuplet(Chord* chord, Rest* place)
{
    Score* score = chord->score();
    if (place->ticks() != chord->ticks()) {
        score->changeCRlen(place, chord->ticks());
    }
    Tuplet* from = chord->tuplet();
    Tuplet* to = place->tuplet();
    Rest* rest = Factory::createRest(score->dummy()->segment());
    rest->setDurationType(chord->durationType());
    rest->setTicks(chord->ticks());
    rest->setTrack(chord->track());
    rest->setTuplet(from);
    const track_idx_t track = place->track();
    score->undoRemoveElement(place);
    changeLayer(chord, track, to);
    score->undoAddCR(rest, chord->measure(), chord->tick());
}

void addTupletForNewNote(Score* score, staff_idx_t staffIdx, const Fraction& tick, track_idx_t track)
{
    const Measure* measure = score->tick2measure(tick);
    const Segment* segment = measure ? measure->findSegment(SegmentType::ChordRest, tick) : nullptr;
    const Tuplet* tuplet = tupletAt(segment, staffIdx);
    if (!tuplet || !isTupletTick(measure, tick) || (segment->cr(track) && segment->cr(track)->tuplet())) {
        return;
    }
    const KeepCursor keepCursor(measure);
    const Tuplet* top = tuplet;
    while (top->tuplet()) {
        top = top->tuplet();
    }
    removeRests(measure, track, top->tick(), top->endTick());
    addTupletLike(top, track, tuplet);
}

static bool hasNotes(const Tuplet* tuplet)
{
    const std::vector<DurationElement*>& elements = tuplet->elements();
    return std::any_of(elements.begin(), elements.end(), [](const DurationElement* e) {
        return e->isTuplet() ? hasNotes(toTuplet(e)) : e->isChord();
    });
}

void removeSpareTuplet(Tuplet* tuplet)
{
    while (tuplet->tuplet()) {
        tuplet = tuplet->tuplet();
    }
    if (hasNotes(tuplet)) {
        return;
    }
    const Measure* measure = tuplet->measure();
    const track_idx_t strack = staff2track(tuplet->staffIdx());
    for (const Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            const Tuplet* other = s->cr(track) ? s->cr(track)->topTuplet() : nullptr;
            if (other && other != tuplet && isSameKind(other, tuplet) && hasNotes(other)) {
                const KeepCursor keepCursor(measure);
                tuplet->score()->cmdDeleteTuplet(tuplet, false);
                return;
            }
        }
    }
}

void joinTuplets(Chord* chord)
{
    Tuplet* tuplet = chord->tuplet();
    Rest* place = tuplet ? placeInOtherTuplet(chord, chord->endTick()) : nullptr;
    if (!place || !hasNotes(place->topTuplet())) {
        return;
    }
    for (const Segment* s = chord->measure()->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        const ChordRest* cr = s->cr(chord->track());
        if (cr && cr != chord && cr->isChord() && cr->topTuplet() == chord->topTuplet()) {
            return; // the other notes need the tuplet they are in
        }
    }
    moveToTuplet(chord, place);
    removeSpareTuplet(tuplet);
}

//! Before a note in a tuplet is made longer, up to the given time
static bool makeRoomInTuplet(Chord* chord, const Fraction& end)
{
    if (hasNoNotes(chord->measure(), chord->track(), chord->tick(), end, chord)) {
        return true;
    }
    Rest* place = placeInOtherTuplet(chord, end);
    if (!place) {
        const Score* score = chord->score();
        const Tuplet* top = chord->topTuplet();
        const track_idx_t strack = staff2track(chord->staffIdx());
        for (track_idx_t track = strack; !place && track < strack + VOICES; ++track) {
            if (isFree(score, track, top->tick(), top->endTick())) {
                removeRests(chord->measure(), track, top->tick(), top->endTick());
                addTupletLike(top, track, chord->tuplet());
                place = toRest(chord->segment()->cr(track));
            }
        }
    }
    if (!place) {
        return false;
    }
    moveToTuplet(chord, place);
    return true;
}

bool makeRoomToLengthen(Chord* chord, const Fraction& ticks)
{
    Score* score = chord->score();
    const Fraction tick = chord->tick();
    const Fraction end = tick + actualTicks(ticks, chord->tuplet(), chord->staff()->timeStretch(tick));
    if (chord->tremoloTwoChord()) {
        score->undoRemoveElement(chord->tremoloTwoChord()); // it needs two notes of the same length
    }
    // Notes tied to these are not next notes but the rest of the same ones, so the new length takes their place
    std::vector<Note*> continuations;
    for (const Note* note : chord->notes()) {
        for (const Tie* tie = note->tieForNonPartial(); tie && tie->endNote() && tie->endNote()->tick() < end;
             tie = tie->endNote()->tieForNonPartial()) {
            continuations.push_back(tie->endNote());
        }
    }
    for (Note* note : continuations) {
        if (note->chord()->tuplet()) {
            score->deleteItem(note); // leaves a rest
        } else if (note->chord()->notes().size() > 1) {
            score->undoRemoveElement(note);
        } else {
            score->removeChordRest(note->chord(), true);
        }
    }
    if (chord->tuplet()) {
        return makeRoomInTuplet(chord, end);
    }
    if (isFree(score, chord->track(), chord->endTick(), tick + ticks)) {
        return true;
    }

    const track_idx_t strack = staff2track(chord->staffIdx());
    for (track_idx_t track = strack; track < strack + VOICES; ++track) {
        if (!isFree(score, track, tick, tick + ticks)) {
            continue;
        }
        moveToLayer(chord, track);
        return true;
    }
    return false;
}

std::vector<Note*> extendToNextNote(Chord* chord, const std::vector<Note*>& notes)
{
    Score* score = chord->score();
    const staff_idx_t staffIdx = chord->staffIdx();

    // Where the next note starts. A note tied to the one before it is not a new note.
    auto startsNote = [staffIdx](const Segment* s) {
        for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
            const ChordRest* cr = s->cr(track);
            const std::vector<Note*> all = cr && cr->isChord() ? toChord(cr)->notes() : std::vector<Note*>();
            if (std::any_of(all.begin(), all.end(), [](const Note* note) { return !note->tieBack(); })) {
                return true;
            }
        }
        return false;
    };
    const Segment* next = chord->segment();
    do {
        next = next->next1(SegmentType::ChordRest);
    } while (next && (next->tick() < chord->endTick() || !startsNote(next)));
    const Fraction end = next ? next->tick() : score->endTick();
    const bool isTied = std::any_of(notes.begin(), notes.end(), [](const Note* note) { return note->tieFor(); });
    if (notes.empty() || isTied || end <= chord->endTick()) {
        return {};
    }

    if (!chord->tuplet() && notes.size() == chord->notes().size()) {
        score->changeCRlen(chord, end - chord->tick());
        std::vector<Note*> added;
        for (const Note* note : notes) {
            for (const Tie* tie = note->tieFor(); tie && tie->endNote() && tie->endNote()->tick() < end; tie = tie->endNote()->tieFor()) {
                added.push_back(tie->endNote());
            }
        }
        return added;
    }

    // Some notes of a chord, or a note in a tuplet: notes tied to them fill the rest
    const Fraction from = chord->endTick();
    const track_idx_t track = trackForNewNote(score, staffIdx, from, end - from);
    if (track == muse::nidx) {
        return {};
    }
    addTupletForNewNote(score, staffIdx, from, track);
    std::vector<Note*> added;
    score->setNoteRest(score->tick2measure(from)->undoGetSegment(SegmentType::ChordRest, from), track,
                       notes.front()->noteVal(), end - from);
    for (Note* note : notes) {
        Note* previous = note;
        for (Segment* s = score->tick2segment(from, true, SegmentType::ChordRest); s && s->tick() < end; s = s->next1(SegmentType::ChordRest)) {
            if (!s->cr(track) || !s->cr(track)->isChord()) {
                continue;
            }
            Chord* c = toChord(s->cr(track));
            Note* next = note == notes.front() ? c->upNote() : score->addNote(c, note->noteVal());
            if (!previous->tieFor()) {
                Tie* tie = Factory::createTie(previous);
                tie->setStartNote(previous);
                tie->setEndNote(next);
                tie->setTrack(previous->track());
                tie->setTick(previous->tick());
                tie->setTicks(next->tick() - previous->tick());
                score->undoAddElement(tie);
            }
            added.push_back(next);
            previous = next;
        }
    }
    return added;
}

//---------------------------------------------------------
//   Markings
//---------------------------------------------------------

std::pair<Chord*, Chord*> outerChords(const Selection& range, staff_idx_t staffIdx)
{
    Chord* first = nullptr;
    Chord* last = nullptr;
    for (const Segment* s = range.startSegment(); s && s != range.endSegment(); s = s->next1MM()) {
        ChordRest* cr = s->isChordRestType() ? closest(s, staffIdx, nullptr) : nullptr;
        if (cr && cr->isChord()) {
            first = first ? first : toChord(cr);
            last = toChord(cr);
        }
    }
    return { first, last };
}

ChordRest* outerChordRest(const Measure* measure, const ChordRest* near, bool isLast)
{
    if (enabled()) {
        for (const Segment* s = isLast ? measure->last(SegmentType::ChordRest) : measure->first(SegmentType::ChordRest); s;
             s = isLast ? s->prev(SegmentType::ChordRest) : s->next(SegmentType::ChordRest)) {
            if (ChordRest* cr = closest(s, near->staffIdx(), near)) {
                return cr;
            }
        }
    }
    return isLast ? measure->lastChordRest(near->track()) : measure->firstChordRest(near->track());
}

void updateSlurs(Score* score, const Fraction& from, const Fraction& to)
{
    auto isSeen = [score](const EngravingItem* stored, const Fraction& tick, track_idx_t track) {
        const Segment* segment = score->tick2segment(tick, true, SegmentType::ChordRest);
        const ChordRest* cr = segment ? segment->cr(track) : nullptr;
        if (stored && stored->isChord() && toChord(stored)->isGrace()) {
            return cr && stored->parentItem() == cr;
        }
        return cr && !(cr->isRest() && toRest(cr)->isGap());
    };

    std::vector<Slur*> slurs;
    for (const auto& interval : score->spannerMap().findOverlapping(from.ticks(), to.ticks())) {
        if (interval.value->isSlur() && appliesTo(score, interval.value->staffIdx(), interval.value->tick())) {
            slurs.push_back(toSlur(interval.value));
        }
    }
    for (Slur* slur : slurs) {
        const bool startIsSeen = isSeen(slur->startElement(), slur->tick(), slur->track());
        if (startIsSeen && isSeen(slur->endElement(), slur->tick2(), slur->effectiveTrack2())) {
            continue;
        }
        ChordRest* start = startIsSeen ? slur->startCR() : nullptr;
        ChordRest* end = nullptr;
        for (Segment* s = start ? score->tick2leftSegment(slur->tick2(), false, SegmentType::ChordRest) : nullptr;
             s && !end && s->tick() > slur->tick(); s = s->prev1(SegmentType::ChordRest)) {
            end = closest(s, track2staff(slur->effectiveTrack2()), start);
        }
        if (!end) {
            score->undoRemoveElement(slur);
            continue;
        }
        for (EngravingObject* e : slur->linkList()) {
            Spanner* s = toSpanner(e);
            score->undoStack()->pushWithoutPerforming(new ChangeStartEndSpanner(s, s->startElement(), s->endElement()));
        }
        slur->undoChangeProperty(Pid::SPANNER_TICKS, end->tick() - slur->tick());
        const int diff = int(end->track()) - int(slur->track());
        for (EngravingObject* e : slur->linkList()) {
            Spanner* s = toSpanner(e);
            s->undoChangeProperty(Pid::SPANNER_TRACK2, track_idx_t(int(s->track()) + diff));
        }
        slur->undoChangeStartEndElements(start, end);
    }
}

const Segment* nextStart(const Segment* segment)
{
    const Segment* next = segment->next();
    if (!enabled()) {
        return next;
    }
    const Score* score = segment->score();
    auto somethingStarts = [score](const Segment* s) {
        for (staff_idx_t staffIdx = 0; s->isChordRestType() && staffIdx < score->nstaves(); ++staffIdx) {
            if (closest(s, staffIdx, nullptr)) {
                return true;
            }
        }
        return s->tick() == s->measure()->endTick();
    };
    while (next && (next->tick() == segment->tick() || !somethingStarts(next))) {
        next = next->next();
    }
    return next;
}

size_t collisionGroup(const Spanner* spanner)
{
    if (!enabled()) {
        return 0;
    }
    const bool isSostenuto = spanner->isPedal() && toPedal(spanner)->isSostenuto();
    return spanner->staffIdx() * 2 + (isSostenuto ? 1 : 0);
}

track_idx_t trackForLine(const Spanner* line, const Segment* start, staff_idx_t staffIdx)
{
    if (line->isTrill() && start && start->isChordRestType() && appliesTo(start->score(), staffIdx, start->tick())) {
        if (const ChordRest* cr = closest(start, staffIdx, nullptr)) {
            return cr->track();
        }
    }
    return staff2track(staffIdx);
}

bool isTrilled(const Spanner* trill, const Chord* chord)
{
    const EngravingItem* start = trill->startElement();
    if (!enabled() || !start || !start->isChord() || start == chord) {
        return true;
    }
    return chord->tick() >= toChord(start)->endTick();
}

void spanWholeStaff(Arpeggio* arpeggio)
{
    Chord* chord = arpeggio->chord();
    Score* score = chord->score();
    Chord* first = nullptr;
    const Chord* last = nullptr;
    for (track_idx_t track = staff2track(chord->staffIdx()); track < staff2track(chord->staffIdx() + 1); ++track) {
        EngravingItem* e = chord->segment()->element(track);
        if (!e || !e->isChord()) {
            continue;
        }
        if (toChord(e)->arpeggio() && arpeggio->isArpeggio()) {
            score->undoRemoveElement(toChord(e)->arpeggio());
        }
        first = first ? first : toChord(e);
        last = toChord(e);
    }
    arpeggio->setTrack(first->track());
    arpeggio->setParent(first);
    arpeggio->setSpan(int(last->track() - first->track()) + 1);
}

const Arpeggio* arpeggioOf(const Chord* chord)
{
    if (chord->arpeggio() || !enabled() || chord->isGrace()) {
        return chord->arpeggio();
    }
    return chord->spanArpeggio() && chord->spanArpeggio()->isArpeggio() ? chord->spanArpeggio() : nullptr;
}

Chord* secondChordForTremolo(Chord* first)
{
    Score* score = first->score();
    Chord* second = nullptr;
    if (first->tuplet()) {
        // The notes of a tuplet stay in its layer
        for (const Segment* s = first->segment()->next(SegmentType::ChordRest); s && !second; s = s->next(SegmentType::ChordRest)) {
            ChordRest* cr = s->cr(first->track());
            if (cr) {
                return cr->isChord() && cr->ticks() == first->ticks() ? toChord(cr) : nullptr;
            }
        }
        return nullptr;
    }

    const Segment* segment = first->measure()->findSegment(SegmentType::ChordRest, first->endTick());
    second = segment ? chordOfLength(segment, first->staffIdx(), first->ticks()) : nullptr;
    if (!second || second->tuplet() || second->track() == first->track()) {
        return second && !second->tuplet() ? second : nullptr;
    }

    // One layer has to hold both
    const track_idx_t strack = staff2track(first->staffIdx());
    for (track_idx_t track = strack; track < strack + VOICES; ++track) {
        if (isFree(score, track, first->tick(), second->endTick(), { first, second })) {
            moveToLayer(first, track);
            moveToLayer(second, track);
            return second;
        }
    }
    return nullptr;
}

void setInputTick(InputState& is, const Score* score, const Fraction& tick)
{
    const Measure* measure = score->tick2measure(tick);
    Segment* segment = measure && tick < measure->endTick() ? segmentAtOrBefore(measure, tick) : nullptr;
    if (segment) { // at the end of the score, the cursor stays where it is
        is.setSegment(segment);
        is.setOffset(tick - segment->tick());
    }
}

void prepareInput(InputState& is)
{
    if (is.segment() && !is.offset().isZero()) {
        is.setSegment(is.segment()->measure()->undoGetSegment(SegmentType::ChordRest, is.tick()));
    }
}

Fraction nextInputTick(const InputState& is, const Score* score, bool forward)
{
    const Fraction tick = is.tick();
    const Measure* measure = score->tick2measure(tick);
    if (!measure) {
        return Fraction(-1, 1);
    }

    const std::vector<Fraction> ticks = inputTicks(measure, is.staffIdx(), is.snapTicks());
    if (forward) {
        const auto next = std::upper_bound(ticks.begin(), ticks.end(), tick);
        if (next != ticks.end()) {
            return *next;
        }
        measure = measure->nextMeasure();
        return measure ? measure->tick() : Fraction(-1, 1);
    }

    const auto here = std::lower_bound(ticks.begin(), ticks.end(), tick);
    if (here != ticks.begin()) {
        return *std::prev(here);
    }
    measure = measure->prevMeasure();
    if (!measure) {
        return Fraction(-1, 1);
    }
    const std::vector<Fraction> before = inputTicks(measure, is.staffIdx(), is.snapTicks());
    return before.empty() ? measure->tick() : before.back();
}

//---------------------------------------------------------
//   Moving through the score with the keyboard
//---------------------------------------------------------

ChordRest* closest(const Segment* segment, staff_idx_t staffIdx, const ChordRest* from)
{
    const bool fromChord = from && from->isChord();
    ChordRest* best = nullptr;
    int bestDistance = 0;
    for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
        ChordRest* cr = segment->cr(track);
        if (!cr || (cr->isRest() && toRest(cr)->isGap())) {
            continue;
        }
        if (!cr->isChord()) {
            best = best ? best : cr;
            continue;
        }
        // Coming from a rest, or from nothing: the highest note
        const int pitch = toChord(cr)->upNote()->pitch();
        const int distance = fromChord ? std::abs(pitch - toChord(from)->upNote()->pitch()) : -pitch;
        const bool isBetter = !best || !best->isChord() || distance < bestDistance
                              || (distance == bestDistance && pitch > toChord(best)->upNote()->pitch());
        if (isBetter) {
            best = cr;
            bestDistance = distance;
        }
    }
    return best;
}

ChordRest* shown(ChordRest* cr)
{
    if (!cr || !cr->isRest() || !toRest(cr)->isGap() || !appliesTo(cr->score(), cr->staffIdx(), cr->tick())) {
        return cr;
    }
    for (const Segment* s = cr->segment(); s; s = s->prev(SegmentType::ChordRest)) {
        ChordRest* found = closest(s, cr->staffIdx(), nullptr);
        if (found && found->isChord()) {
            return found;
        }
    }
    return cr;
}

EngravingItem* neighbour(EngravingItem* item, bool up)
{
    const ChordRest* cr = item->isNote() ? toNote(item)->chord() : toChordRest(item);
    const Score* score = cr->score();
    const Fraction tick = cr->tick();

    for (staff_idx_t staffIdx = cr->staffIdx(); staffIdx < score->nstaves(); staffIdx += up ? -1 : 1) {
        std::vector<EngravingItem*> here; // from low to high
        for (const Segment* s = cr->measure()->first(SegmentType::ChordRest); s && s->tick() <= tick; s = s->next(SegmentType::ChordRest)) {
            for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
                ChordRest* other = s->cr(track);
                if (!other || (other->endTick() <= tick && other != cr) || (other->isRest() && toRest(other)->isGap())) {
                    continue;
                }
                if (other->isChord()) {
                    here.insert(here.end(), toChord(other)->notes().begin(), toChord(other)->notes().end());
                } else {
                    here.push_back(other);
                }
            }
        }
        auto pitch = [](const EngravingItem* e) { return e->isNote() ? toNote(e)->pitch() : -1; };
        std::stable_sort(here.begin(), here.end(), [pitch](const EngravingItem* a, const EngravingItem* b) {
            return pitch(a) < pitch(b);
        });
        if (here.empty()) {
            continue;
        }
        if (staffIdx != cr->staffIdx()) {
            return up ? here.front() : here.back();
        }
        const auto it = std::find(here.begin(), here.end(), item);
        if (it != here.end() && up && std::next(it) != here.end()) {
            return *std::next(it);
        }
        if (it != here.end() && !up && it != here.begin()) {
            return *std::prev(it);
        }
    }
    return item;
}

//---------------------------------------------------------
//   Rests
//---------------------------------------------------------

static void fillTuplet(Tuplet* tuplet, const Fraction& from, const Fraction& to)
{
    Fraction ratio = tuplet->ratio();
    for (const Tuplet* t = tuplet->tuplet(); t; t = t->tuplet()) {
        ratio *= t->ratio();
    }
    Fraction tick = from;
    for (const TDuration& duration : toDurationList(((to - from) * ratio).reduced(), true)) {
        Segment* segment = tuplet->measure()->getSegment(SegmentType::ChordRest, tick);
        if (segment->element(tuplet->track())) {
            return;
        }
        Rest* rest = Factory::createRest(segment);
        rest->setDurationType(duration);
        rest->setTicks(duration.fraction());
        rest->setTrack(tuplet->track());
        rest->setGap(true);
        segment->add(rest);
        tuplet->add(rest);
        tick += duration.fraction() / ratio;
    }
}

//! The rests of a tuplet that do not show are not saved
static void completeTuplet(Tuplet* tuplet)
{
    tuplet->sortElements();
    const std::vector<DurationElement*> elements = tuplet->elements();
    Fraction tick = tuplet->tick();
    for (DurationElement* e : elements) {
        if (e->tick() > tick) {
            fillTuplet(tuplet, tick, e->tick());
        }
        if (e->isTuplet()) {
            completeTuplet(toTuplet(e));
        }
        tick = std::max(tick, e->tick() + e->actualTicks());
    }
    const Fraction end = tuplet->tick() + tuplet->actualTicks();
    if (tick < end) {
        fillTuplet(tuplet, tick, end);
    }
    tuplet->sortElements();
}

static void completeTuplets(const Measure* measure, staff_idx_t staffIdx)
{
    std::set<Tuplet*> tuplets;
    for (const Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = staff2track(staffIdx); track < staff2track(staffIdx + 1); ++track) {
            if (const ChordRest* cr = s->cr(track)) {
                if (Tuplet* tuplet = cr->topTuplet()) {
                    tuplets.insert(tuplet);
                }
            }
        }
    }
    for (Tuplet* tuplet : tuplets) {
        completeTuplet(tuplet);
    }
}

//! Reading leaves places in the bar where nothing is. It also puts a text at a place of its own when the notes that
//! start there are in a layer that is read later.
static void tidySegments(Measure* measure)
{
    for (Segment* s = measure->first(); s;) {
        Segment* next = s->next();
        Segment* notes = s->isTimeTickType() ? measure->findSegment(SegmentType::ChordRest, s->tick()) : nullptr;
        if (notes) {
            const std::vector<EngravingItem*> annotations = s->annotations();
            for (EngravingItem* item : annotations) {
                s->removeAnnotation(item);
                item->setParent(notes);
                notes->add(item);
            }
        } else if (s->isChordRestType() && s->empty()) {
            measure->score()->undoRemoveElement(s);
        }
        s = next;
    }
}

void prepareAfterReading(MasterScore* score)
{
    if (!enabled()) {
        return;
    }
    const ScoreLoad loading; // changes made while loading are not in the undo history
    for (Measure* m = score->firstMeasure(); m; m = m->nextMeasure()) {
        for (staff_idx_t staffIdx = 0; staffIdx < score->nstaves(); ++staffIdx) {
            if (appliesTo(score, staffIdx, m->tick())) {
                completeTuplets(m, staffIdx);
                updateRests(m, staffIdx);
            }
        }
    }
    for (Score* s : score->scoreList()) {
        for (Measure* m = s->firstMeasure(); m; m = m->nextMeasure()) {
            tidySegments(m);
        }
    }
    updateSlurs(score, Fraction(0, 1), score->endTick());
}

void updateRests(Measure* measure, staff_idx_t staffIdx)
{
    if (measure->isMMRest() || measure->isMeasureRepeatGroup(staffIdx)) {
        return;
    }

    Score* score = measure->score();
    const track_idx_t strack = staff2track(staffIdx);
    const std::vector<Span> sounding = soundingSpans(measure, staffIdx);

    // Time that needs no rest in layer 0. Time in a tuplet of another layer is left to the rests of the tuplet: what
    // is left between a tuplet and other notes often cannot be written outside of the tuplet.
    std::vector<Span> taken = sounding;
    std::vector<Span> shownInTuplets;
    for (track_idx_t track = strack; track < strack + VOICES; ++track) {
        for (Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
            ChordRest* cr = s->cr(track);
            if (!cr || !cr->isRest() || !cr->tuplet()) {
                continue;
            }
            const Span span { cr->tick(), cr->endTick() };
            const bool show = !touches(sounding, span.from, span.to) && !touches(shownInTuplets, span.from, span.to);
            replaceGap(toRest(cr), !show);
            if (show) {
                shownInTuplets.push_back(span);
            }
            if (track != strack) {
                taken.push_back(span);
            }
        }
    }
    taken = merged(std::move(taken));

    // Time in layer 0 that is filled already: notes, tuplets, and rests that follow the rule
    std::vector<Span> covered;
    std::vector<Rest*> toRemove;
    for (Segment* s = measure->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        for (track_idx_t track = strack; track < strack + VOICES; ++track) {
            ChordRest* cr = s->cr(track);
            if (!cr) {
                continue;
            }
            const Span span { cr->tick(), cr->endTick() };
            if (cr->isChord() || cr->tuplet()) {
                if (track == strack) {
                    covered.push_back(span);
                }
                continue;
            }
            Rest* rest = toRest(cr);
            const bool follows = track == strack
                                 && (rest->isGap() ? contains(taken, span.from, span.to) : !touches(taken, span.from, span.to));
            if (follows) {
                covered.push_back(span);
            } else {
                toRemove.push_back(rest);
            }
        }
    }

    // Split what is left of layer 0 wherever a note starts or stops sounding, and fill it
    std::vector<Fraction> cuts { measure->tick(), measure->endTick() };
    for (const std::vector<Span>* spans : std::initializer_list<const std::vector<Span>*> { &taken, &covered }) {
        for (const Span& span : *spans) {
            cuts.push_back(span.from);
            cuts.push_back(span.to);
        }
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

    struct Fill {
        Span span;
        bool gap = false;
    };
    std::vector<Fill> fills;
    for (size_t i = 0; i + 1 < cuts.size(); ++i) {
        const Span span { cuts[i], cuts[i + 1] };
        if (touches(covered, span.from, span.to)) {
            continue;
        }
        const bool gap = touches(taken, span.from, span.to);
        if (!fills.empty() && fills.back().gap == gap && fills.back().span.to == span.from) {
            fills.back().span.to = span.to;
        } else {
            fills.push_back({ span, gap });
        }
    }

    const Fraction stretch = score->staff(staffIdx)->timeStretch(measure->tick());
    const KeepCursor keepCursor(measure);
    for (Rest* rest : toRemove) {
        if (rest->selected()) {
            score->deselect(rest);
        }
        score->undoRemoveElement(rest);
    }
    for (const Fill& fill : fills) {
        measure->fillGap((fill.span.from - measure->tick()) * stretch, (fill.span.to - fill.span.from) * stretch,
                         strack, stretch, fill.gap);
    }
}
}
