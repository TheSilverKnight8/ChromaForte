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

#include "performance.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "global/serialization/json.h"

#include "../dom/chord.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/repeatlist.h"
#include "../dom/tempo.h"

#include "log.h"

using namespace mu::engraving;
using namespace muse;
using namespace muse::mpe;

static constexpr int FILE_VERSION = 1;
static constexpr int TIME_STEP_TICKS = Constants::DIVISION / 16;

//---------------------------------------------------------
//   PerformanceTimeline
//---------------------------------------------------------

PerformanceTimeline::PerformanceTimeline(const RepeatList& repeats, const TempoPoints& tempo)
{
    std::unordered_map<const Measure*, int> passes;
    for (const RepeatSegment* segment : repeats) {
        for (const Measure* measure : segment->measureList()) {
            const int tick = measure->tick().ticks();
            m_bars.push_back({ measure, segment->utick + tick - segment->tick, measure->endTick().ticks() - tick, ++passes[measure] });
        }
    }

    resolvePoints(tempo);
    calculateTimes(repeats);
}

const PerformanceTimeline::Bar* PerformanceTimeline::barAt(int utick) const
{
    auto it = std::upper_bound(m_bars.begin(), m_bars.end(), utick, [](int t, const Bar& bar) { return t < bar.utick; });
    if (it != m_bars.begin()) {
        --it;
    }
    return it == m_bars.end() ? nullptr : &*it;
}

int PerformanceTimeline::ticks() const
{
    return m_bars.empty() ? 0 : m_bars.back().utick + m_bars.back().ticks;
}

void PerformanceTimeline::resolvePoints(const TempoPoints& tempo)
{
    if (m_bars.empty()) {
        return;
    }

    std::map<int, Point> points { { 0, { 0, 1.0, Point::NOT_STORED } }, { ticks(), { ticks(), 1.0, Point::NOT_STORED } } };

    if (!tempo.empty()) {
        std::unordered_map<NoteSounding, const Bar*, NoteSoundingHash> bars; // by measure and pass
        for (const Bar& bar : m_bars) {
            const EID eid = bar.measure->eid();
            if (eid.isValid()) {
                bars[{ eid, bar.pass, 0 }] = &bar;
            }
        }
        for (size_t i = 0; i < tempo.size(); ++i) {
            const TempoPoint& point = tempo[i];
            const auto it = bars.find({ point.measure, point.pass, 0 });
            if (it == bars.end()) {
                continue; // the measure is gone, or is not repeated any more. It can come back with undo.
            }
            const int utick = it->second->utick + std::clamp(point.offset, 0, it->second->ticks);
            points[utick] = { utick, std::clamp(point.tempo, TempoPoint::MIN, TempoPoint::MAX), int(i) };
        }
    }

    for (const auto& pair : points) {
        m_points.push_back(pair.second);
    }

    // The curve goes through the points smoothly and never goes past them (monotone cubic interpolation, Fritsch and Butland)
    const size_t n = m_points.size();
    m_slopes.assign(n, 0.0);
    const auto width = [this](size_t i) { return double(m_points[i + 1].utick - m_points[i].utick); };
    const auto rise = [this, &width](size_t i) { return (m_points[i + 1].tempo - m_points[i].tempo) / width(i); };
    for (size_t i = 1; i + 1 < n; ++i) {
        const double before = rise(i - 1);
        const double after = rise(i);
        if (before * after > 0.0) {
            const double w1 = 2.0 * width(i) + width(i - 1);
            const double w2 = width(i) + 2.0 * width(i - 1);
            m_slopes[i] = (w1 + w2) / (w1 / before + w2 / after);
        }
    }
}

double PerformanceTimeline::tempoAt(double utick) const
{
    if (m_points.empty()) {
        return 1.0;
    }
    auto next = std::upper_bound(m_points.begin(), m_points.end(), utick, [](double t, const Point& p) { return t < p.utick; });
    if (next == m_points.begin()) {
        return m_points.front().tempo;
    }
    if (next == m_points.end()) {
        return m_points.back().tempo;
    }
    const Point& b = *next;
    const Point& a = *std::prev(next);
    const size_t i = std::distance(m_points.begin(), next) - 1;
    const double width = b.utick - a.utick;
    const double t = (utick - a.utick) / width;
    const double t2 = t * t;
    const double t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * a.tempo + (t3 - 2 * t2 + t) * width * m_slopes[i]
           + (3 * t2 - 2 * t3) * b.tempo + (t3 - t2) * width * m_slopes[i + 1];
}

void PerformanceTimeline::calculateTimes(const RepeatList& repeats)
{
    const bool asWritten = std::all_of(m_points.begin(), m_points.end(), [](const Point& p) { return p.tempo == 1.0; });
    if (asWritten) {
        return;
    }

    m_times.push_back({ repeats.writtenTime(0), 0.0 });
    m_times.back().performed = m_times.back().written;

    const auto add = [&](int from, int to) {
        const Time last = m_times.back();
        const double written = repeats.writtenTime(to);
        if (written > last.written) {
            m_times.push_back({ written, last.performed + (written - last.written) / tempoAt((from + to) / 2.0) });
        }
    };

    for (size_t i = 0; i + 1 < m_points.size(); ++i) {
        const int from = m_points[i].utick;
        const int to = m_points[i + 1].utick;
        if (m_points[i].tempo == m_points[i + 1].tempo) {
            add(from, to);
            continue;
        }
        for (int tick = from; tick < to; tick += TIME_STEP_TICKS) {
            add(tick, std::min(tick + TIME_STEP_TICKS, to));
        }
    }
}

template<typename Times, typename Value>
static double convertTime(const Times& times, double secs, Value from, Value to)
{
    if (times.size() < 2 || secs <= times.front().*from) {
        return secs;
    }
    const auto next = std::upper_bound(times.begin(), times.end(), secs, [from](double s, const auto& t) { return s < t.*from; });
    if (next == times.end()) {
        return times.back().*to + (secs - times.back().*from);
    }
    const auto& a = *std::prev(next);
    const auto& b = *next;
    return a.*to + (secs - a.*from) * (b.*to - a.*to) / (b.*from - a.*from);
}

double PerformanceTimeline::toPerformed(double writtenSecs) const
{
    return convertTime(m_times, writtenSecs, &Time::written, &Time::performed);
}

double PerformanceTimeline::toWritten(double performedSecs) const
{
    return convertTime(m_times, performedSecs, &Time::performed, &Time::written);
}

//---------------------------------------------------------
//   Performance
//---------------------------------------------------------

void Performance::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    ++m_revision;
    if (!active) {
        m_performedNotes.clear();
    }
    m_changed.notify();
}

void Performance::apply(PerformanceEdit& edit)
{
    for (auto& [sounding, change] : edit.notes) {
        NoteChange before;
        const auto it = m_notes.find(sounding);
        if (it != m_notes.end()) {
            before = it->second;
        }
        if (change.isNone()) {
            m_notes.erase(sounding);
        } else {
            m_notes[sounding] = change;
        }
        change = before;
    }
    if (edit.tempo) {
        std::swap(m_tempo, *edit.tempo);
    }
    std::reverse(edit.notes.begin(), edit.notes.end()); // in case a note is in it twice

    ++m_revision;
    m_changed.notify();
}

int mu::engraving::loudnessOf(const mpe::NoteEvent& event)
{
    // As in FluidSequencer::noteVelocity
    const ExpressionContext& expression = event.expressionCtx();
    if (expression.velocityOverride) {
        return std::clamp(int(std::lround(*expression.velocityOverride * 127)), 1, 127);
    }
    const dynamic_level_t level = expression.expressionCurve.maxAmplitudeLevel();
    double steps = double(level - dynamicLevelFromType(mpe::DynamicType::ppp)) / DYNAMIC_LEVEL_STEP;
    if (level == dynamicLevelFromType(mpe::DynamicType::Natural)) {
        steps -= 0.5;
    }
    return std::clamp(int(std::lround(16 + steps * 16)), 16, 127);
}

void Performance::perform(const Chord* chord, int utick, const std::vector<const Note*>& sources, PlaybackEventList& events)
{
    if (sources.size() != events.size()) {
        LOGW() << "the notes of a chord could not be told apart, it is played as written";
        return;
    }

    const RepeatList& repeats = m_score->repeatList();
    const PerformanceTimeline& timeline = repeats.timeline();
    const PerformanceTimeline::Bar* bar = timeline.barAt(utick);
    const Measure* measure = chord->measure();
    if (!bar || !measure) {
        return;
    }

    int later = 0;
    for (const Measure* m = bar->measure; m && m != measure && m->tick() > measure->tick(); m = m->prevMeasure()) {
        ++later;
    }

    const double tickDuration = 1000000.0 / (Constants::DIVISION * playedTempo(m_score, chord->tick().ticks(), utick).val);

    std::vector<const Note*> done;
    for (size_t i = 0; i < events.size(); ++i) {
        const Note* note = sources[i];
        if (std::find(done.begin(), done.end(), note) != done.end() || !std::holds_alternative<mpe::NoteEvent>(events[i])) {
            continue;
        }
        done.push_back(note);

        // An ornament plays several notes for one, they move together
        PerformedNote performed { note, bar->pass, later, std::numeric_limits<timestamp_t>::max(), 0, 0, {}, utick, tickDuration };
        timestamp_t end = 0;
        for (size_t j = i; j < events.size(); ++j) {
            if (sources[j] != note) {
                continue;
            }
            const mpe::NoteEvent& event = std::get<mpe::NoteEvent>(events[j]);
            performed.start = std::min(performed.start, event.arrangementCtx().actualTimestamp);
            end = std::max(end, event.arrangementCtx().actualTimestamp + event.arrangementCtx().actualDuration);
            performed.loudness = std::max(performed.loudness, loudnessOf(event));
        }
        performed.duration = end - performed.start;

        const auto it = m_notes.find({ note->eid(), bar->pass, later });
        if (it != m_notes.end()) {
            performed.change = it->second;

            const double shift = it->second.shift * tickDuration;
            const double length = std::clamp(it->second.length, NoteChange::MIN_LENGTH, NoteChange::MAX_LENGTH);

            for (size_t j = i; j < events.size(); ++j) {
                if (sources[j] != note) {
                    continue;
                }
                const mpe::NoteEvent& event = std::get<mpe::NoteEvent>(events[j]);
                ArrangementContext arrangement = event.arrangementCtx();
                const double from = performed.start + shift + (arrangement.actualTimestamp - performed.start) * length;
                const double to = from + arrangement.actualDuration * length;
                arrangement.actualTimestamp = std::max<timestamp_t>(std::llround(from), 0);
                arrangement.actualDuration = std::max<duration_t>(std::llround(to) - arrangement.actualTimestamp, 1000);

                ExpressionContext expression = event.expressionCtx();
                expression.velocityChange = it->second.loudness / 127.f;

                events[j] = mpe::NoteEvent(std::move(arrangement), PitchContext(event.pitchCtx()), std::move(expression));
            }
        }

        m_performedNotes.push_back(performed);
    }
}

Performance* mu::engraving::activePerformance(const Score* score)
{
    const MasterScore* master = score ? score->masterScore() : nullptr;
    Performance* performance = master ? master->performance() : nullptr;
    return performance && performance->isActive() ? performance : nullptr;
}

BeatsPerSecond mu::engraving::playedTempo(const Score* score, int tick, int utick)
{
    const BeatsPerSecond written = score->tempomap()->multipliedTempo(tick);
    return activePerformance(score) ? BeatsPerSecond(written.val * score->repeatList().timeline().tempoAt(utick)) : written;
}

void Performance::read(const ByteArray& json)
{
    if (json.empty()) {
        return;
    }

    std::string err;
    const JsonDocument doc = JsonDocument::fromJson(json, &err);
    if (!err.empty() || !doc.isObject()) {
        LOGE() << "failed to read the performance: " << err;
        return;
    }

    // Anything can be in a damaged file, and a JsonValue may only be asked for the type it has
    const auto number = [](const JsonObject& obj, const char* key, double byDefault) {
        const JsonValue value = obj.value(key);
        const double result = value.isNumber() ? value.toDouble() : byDefault;
        return std::isfinite(result) ? result : byDefault;
    };
    const auto integer = [&number](const JsonObject& obj, const char* key, int byDefault) {
        static constexpr double LIMIT = 1e9;
        return int(std::lround(std::clamp(number(obj, key, byDefault), -LIMIT, LIMIT)));
    };
    const auto eid = [](const JsonObject& obj, const char* key) {
        const JsonValue value = obj.value(key);
        return value.isString() ? EID::fromStdString(value.toStdString()) : EID::invalid();
    };
    const auto objects = [](const JsonObject& obj, const char* key) {
        std::vector<JsonObject> result;
        const JsonValue value = obj.value(key);
        const JsonArray array = value.isArray() ? value.toArray() : JsonArray();
        for (size_t i = 0; i < array.size(); ++i) {
            if (array.at(i).isObject()) {
                result.push_back(array.at(i).toObject());
            }
        }
        return result;
    };

    const JsonObject root = doc.rootObject();
    if (integer(root, "version", 0) > FILE_VERSION) {
        LOGW() << "the performance was saved by a newer version";
    }

    m_notes.clear();
    m_tempo.clear();

    for (const JsonObject& obj : objects(root, "tempo")) {
        const TempoPoint point { eid(obj, "measure"), integer(obj, "pass", 1), integer(obj, "offset", 0), number(obj, "tempo", 0.0) };
        if (point.measure.isValid() && point.tempo > 0.0) {
            m_tempo.push_back(point);
        }
    }

    for (const JsonObject& obj : objects(root, "notes")) {
        const NoteSounding sounding { eid(obj, "note"), integer(obj, "pass", 1), integer(obj, "later", 0) };
        const NoteChange change { integer(obj, "shift", 0), number(obj, "length", 1.0), integer(obj, "loudness", 0) };
        if (sounding.note.isValid() && change.length > 0.0 && !change.isNone()) {
            m_notes[sounding] = change;
        }
    }

    ++m_revision;
}

ByteArray Performance::toJson() const
{
    JsonArray tempo;
    for (const TempoPoint& point : m_tempo) {
        JsonObject obj;
        obj["measure"] = point.measure.toStdString();
        obj["pass"] = point.pass;
        obj["offset"] = point.offset;
        obj["tempo"] = point.tempo;
        tempo << obj;
    }

    std::map<std::tuple<std::string, int, int>, NoteChange> sorted; // the same performance always gives the same file
    for (const auto& [sounding, change] : m_notes) {
        sorted[{ sounding.note.toStdString(), sounding.pass, sounding.later }] = change;
    }
    JsonArray notes;
    for (const auto& [sounding, change] : sorted) {
        JsonObject obj;
        obj["note"] = std::get<0>(sounding);
        obj["pass"] = std::get<1>(sounding);
        if (std::get<2>(sounding) != 0) {
            obj["later"] = std::get<2>(sounding);
        }
        if (change.shift != 0) {
            obj["shift"] = change.shift;
        }
        if (change.length != 1.0) {
            obj["length"] = change.length;
        }
        if (change.loudness != 0) {
            obj["loudness"] = change.loudness;
        }
        notes << obj;
    }

    JsonObject root;
    root["version"] = FILE_VERSION;
    root["tempo"] = tempo;
    root["notes"] = notes;
    return JsonDocument(root).toJson();
}
