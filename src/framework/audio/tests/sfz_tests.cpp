/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Chromaforte, based on MuseScore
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

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>

#include "global/modularity/ioc.h"

#include "audio/common/audiosanitizer.h"
#include "audio/common/defaultpiano.h"
#include "audio/engine/iaudioengine.h"
#include "audio/engine/internal/synthesizers/sfizz/sfizzsynth.h"
#include "audio/engine/internal/synthesizers/sfizz/sfzparser.h"

#include <sfzcontents.h>

namespace fs = std::filesystem;

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::synth;

namespace {
constexpr samples_t SAMPLE_RATE = 48000;

//! Only what a synthesizer asks for
class AudioEngineFake : public engine::IAudioEngine
{
public:
    void setOutputSpec(const OutputSpec&) override {}
    OutputSpec outputSpec() const override { return {}; }
    async::Channel<OutputSpec> outputSpecChanged() const override { return {}; }

    RenderMode mode() const override { return RenderMode::OfflineMode; }
    void setMode(const RenderMode) override {}
    async::Channel<RenderMode> modeChanged() const override { return m_modeChanged; }

    void execOperation(OperationType, const Operation& func) override { func(); }
    OperationType operation() const override { return OperationType::Undefined; }

    engine::MixerPtr mixer() const override { return nullptr; }

    void processAudioData() override {}
    samples_t process(float*, samples_t) override { return 0; }
    void popAudioData(float*, size_t) override {}

private:
    async::Channel<RenderMode> m_modeChanged;
};

struct Pedal {
    double from = 0.0;
    double to = 0.0;
    mpe::ArticulationType type = mpe::ArticulationType::Pedal;
};

struct TestNote {
    int key = 0;
    double from = 0.0; // in seconds
    double to = 0.0;
    int layer = 0;
    int velocity = 100;
    double tuning = 0.0; // in cents
    std::vector<Pedal> pedals;
};

mpe::timestamp_t microseconds(double seconds)
{
    return static_cast<mpe::timestamp_t>(std::llround(seconds * 1000000.0));
}
}

class Audio_SfzTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        AudioSanitizer::setupEngineThread();

        m_dir = fs::temp_directory_path() / (std::string("chromaforte_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(m_dir);
        fs::create_directories(m_dir);
        m_dir = fs::canonical(m_dir);

        modularity::ioc(modularity::globalCtx())->registerExport<engine::IAudioEngine>("sfz_tests", new AudioEngineFake());
    }

    void TearDown() override
    {
        modularity::ioc(modularity::globalCtx())->unregister<engine::IAudioEngine>("sfz_tests");
        fs::remove_all(m_dir);
    }

    std::string write(const std::string& name, const std::string& text)
    {
        const fs::path path = m_dir / name;
        fs::create_directories(path.parent_path());
        std::ofstream(path) << text;
        return path.string();
    }

    std::string at(const std::string& name) const
    {
        return (m_dir / name).string();
    }

    //! A pure tone for every key that ends at once when the key goes up
    std::string tones(const std::string& opcodes = {})
    {
        return write("tones.sfz", "<region> sample=*sine ampeg_attack=0 ampeg_release=0.001 bend_up=2400 bend_down=-2400 "
                     + opcodes + "\n");
    }

    std::vector<float> play(const std::string& sfz, const std::vector<TestNote>& notes, double seconds, samples_t blockSize = 512)
    {
        SfizzSynth synth({}, modularity::globalCtx());
        EXPECT_TRUE(synth.init(OutputSpec { SAMPLE_RATE, blockSize, 2 }, sfz));

        mpe::PlaybackData data;
        data.setupData = mpe::PlaybackSetupData(mpe::SoundId::Piano, mpe::SoundCategory::Keyboards);
        for (const TestNote& note : notes) {
            data.originEvents[microseconds(note.from)].push_back(makeEvent(note));
        }

        synth.setup(data);
        synth.setIsActive(true);

        const samples_t total = static_cast<samples_t>(seconds * SAMPLE_RATE);
        std::vector<float> buffer(blockSize * 2);
        std::vector<float> left;

        while (left.size() < total) {
            synth.process(buffer.data(), blockSize);
            for (samples_t i = 0; i < blockSize; ++i) {
                left.push_back(buffer[i * 2]);
            }
        }

        return left;
    }

    static mpe::NoteEvent makeEvent(const TestNote& note)
    {
        mpe::ArrangementContext arrangement;
        arrangement.nominalTimestamp = microseconds(note.from);
        arrangement.actualTimestamp = arrangement.nominalTimestamp;
        arrangement.nominalDuration = microseconds(note.to) - arrangement.actualTimestamp;
        arrangement.actualDuration = arrangement.nominalDuration;
        arrangement.voiceLayerIndex = note.layer;

        mpe::PitchContext pitch;
        pitch.nominalPitchLevel = static_cast<mpe::pitch_level_t>(
            std::lround((note.key - mpe::ZERO_PITCH_LEVEL_MIDI_EQUIVALENT + note.tuning / 100.0) * mpe::PITCH_LEVEL_STEP));

        mpe::ExpressionContext expression;
        expression.velocityOverride = note.velocity / 127.f;
        for (const Pedal& pedal : note.pedals) {
            mpe::ArticulationMeta meta(pedal.type, {}, microseconds(pedal.from), microseconds(pedal.to - pedal.from));
            expression.articulations.emplace(pedal.type, mpe::ArticulationAppliedData(std::move(meta), 0, mpe::HUNDRED_PERCENT));
        }

        return mpe::NoteEvent(std::move(arrangement), std::move(pitch), std::move(expression));
    }

    static double frequency(double key)
    {
        return 440.0 * std::exp2((key - 69.0) / 12.0);
    }

    //! How loud a frequency is around a moment
    static double level(const std::vector<float>& sound, double seconds, double frequency, double length = 0.1)
    {
        const size_t count = static_cast<size_t>(length * SAMPLE_RATE);
        const size_t from = static_cast<size_t>(seconds * SAMPLE_RATE) - count / 2;
        double re = 0.0;
        double im = 0.0;
        for (size_t i = 0; i < count; ++i) {
            const double window = 1.0 - std::cos(2.0 * M_PI * i / count);
            const double phase = 2.0 * M_PI * frequency * i / SAMPLE_RATE;
            re += sound.at(from + i) * window * std::cos(phase);
            im += sound.at(from + i) * window * std::sin(phase);
        }

        return 2.0 * std::hypot(re, im) / count;
    }

    static bool sounds(const std::vector<float>& sound, double seconds, int key)
    {
        return level(sound, seconds, frequency(key)) > 0.001;
    }

    fs::path m_dir;
};

TEST_F(Audio_SfzTests, ContentsListsEveryFile)
{
    write("Samples/A.wav", "x");
    write("Samples/sub/b.wav", "x");
    write("Other/c.wav", "x");
    write("Data/more.txt", "<group> sample=c.wav\n<region> key=3\n<region> key=4 sample=*sine\n");
    const std::string path = write("piano.sfz",
                                   "// <region> sample=comment.wav\n"
                                   "#define $NAME a\n"
                                   "<control> default_path=Samples\\\n"
                                   "<global> sample=$NAME.wav\n"
                                   "<region> key=1\n"
                                   "<region> key=2 sample=sub\\b.wav\n"
                                   "<region> key=5 sample=not here.wav\n"
                                   "<control> default_path=Other/\n"
                                   "#include \"Data/more.txt\"\n");

    const SfzContents contents = readSfzContents(path);

    EXPECT_EQ(contents.path, path);
    EXPECT_EQ(contents.regionCount, 5u);
    EXPECT_EQ(contents.includedFiles, std::set<std::string> { at("Data/more.txt") });
    // "a.wav" is the file "A.wav"
    EXPECT_EQ(contents.samples, (std::set<std::string> { at("Samples/A.wav"), at("Samples/sub/b.wav"), at("Other/c.wav") }));
    EXPECT_EQ(contents.missingSamples, std::set<std::string> { "Samples/not here.wav" });
}

TEST_F(Audio_SfzTests, ParserNamesThePianoAfterItsFile)
{
    const RetVal<SoundFontMeta> piano = SfzParser::parseSfz(write("My Piano.sfz", "<region> sample=*sine"));
    ASSERT_TRUE(piano.ret);
    EXPECT_EQ(piano.val.name, "My Piano");
    EXPECT_TRUE(piano.val.presets.empty());

    EXPECT_FALSE(SfzParser::parseSfz(write("part.sfz", "#define $X 1\n")).ret);
    EXPECT_FALSE(SfzParser::parseSfz(at("not here.sfz")).ret);
}

TEST_F(Audio_SfzTests, OnlyAcousticPianosGetTheDefaultPiano)
{
    for (const char* piano : { "keyboards.piano", "keyboards.piano.grand", "keyboards.piano.upright" }) {
        EXPECT_TRUE(isAcousticPiano(mpe::PlaybackSetupData::fromString(String::fromUtf8(piano)))) << piano;
    }

    for (const char* other : { "keyboards.piano.electric", "keyboards.piano.honky_tonk", "keyboards.piano.toy", "keyboards.harpsichord",
                               "keyboards.organ" }) {
        EXPECT_FALSE(isAcousticPiano(mpe::PlaybackSetupData::fromString(String::fromUtf8(other)))) << other;
    }
}

TEST_F(Audio_SfzTests, NotesStartAndEndOnTime)
{
    const std::vector<float> sound = play(tones(), { { 60, 0.2, 0.5 }, { 67, 0.5, 0.8 } }, 1.0);

    EXPECT_FALSE(sounds(sound, 0.1, 60));
    EXPECT_TRUE(sounds(sound, 0.35, 60));
    EXPECT_FALSE(sounds(sound, 0.35, 67));
    EXPECT_FALSE(sounds(sound, 0.65, 60));
    EXPECT_TRUE(sounds(sound, 0.65, 67));
    EXPECT_FALSE(sounds(sound, 0.9, 67));

    // To the sample
    const auto start = std::find_if(sound.cbegin(), sound.cend(), [](float s) { return std::abs(s) > 1e-6f; }) - sound.cbegin();
    EXPECT_NEAR(static_cast<double>(start), 0.2 * SAMPLE_RATE, 3.0);
}

TEST_F(Audio_SfzTests, BlockSizeDoesNotMatter)
{
    const std::vector<TestNote> notes { { 60, 0.1, 0.4 }, { 64, 0.2, 0.31 }, { 60, 0.4, 0.6 } };

    const std::vector<float> small = play(tones(), notes, 0.8, 64);
    const std::vector<float> large = play(tones(), notes, 0.8, 5000);

    for (double time : { 0.05, 0.15, 0.25, 0.36, 0.5, 0.7 }) {
        for (int key : { 60, 64 }) {
            EXPECT_NEAR(level(small, time, frequency(key)), level(large, time, frequency(key)), 0.01) << time << " " << key;
        }
    }
}

TEST_F(Audio_SfzTests, KeyIsHeldAsLongAsOneLayerHoldsIt)
{
    const std::vector<float> sound = play(tones(), { { 60, 0.1, 0.4, 0 }, { 60, 0.1, 0.8, 1 } }, 1.0);

    EXPECT_TRUE(sounds(sound, 0.3, 60));
    EXPECT_TRUE(sounds(sound, 0.6, 60));
    EXPECT_FALSE(sounds(sound, 0.9, 60));
}

TEST_F(Audio_SfzTests, LayersStrikeAKeyOnce)
{
    const double one = level(play(tones(), { { 60, 0.1, 0.5, 0, 100 } }, 0.5), 0.3, frequency(60));
    const double two = level(play(tones(), { { 60, 0.1, 0.5, 0, 40 }, { 60, 0.1, 0.5, 1, 100 } }, 0.5), 0.3, frequency(60));

    EXPECT_GT(one, 0.01);
    EXPECT_NEAR(one, two, one * 0.01);
}

TEST_F(Audio_SfzTests, HeldKeyCanBeStruckAgain)
{
    // The long note stays down until its end, also after the short one has struck the same key
    const std::vector<float> sound = play(tones(), { { 60, 0.1, 0.9, 0, 40 }, { 60, 0.4, 0.6, 1, 120 } }, 1.2);

    const double before = level(sound, 0.3, frequency(60));
    const double after = level(sound, 0.5, frequency(60));
    EXPECT_GT(after, before * 2.0);
    EXPECT_TRUE(sounds(sound, 0.8, 60));
    EXPECT_FALSE(sounds(sound, 1.0, 60));
}

TEST_F(Audio_SfzTests, RepeatedNotesDoNotStop)
{
    const std::vector<float> sound = play(tones(), { { 60, 0.1, 0.3 }, { 60, 0.3, 0.5 }, { 60, 0.5, 0.7 } }, 1.0);

    EXPECT_TRUE(sounds(sound, 0.2, 60));
    EXPECT_TRUE(sounds(sound, 0.4, 60));
    EXPECT_TRUE(sounds(sound, 0.6, 60));
    EXPECT_FALSE(sounds(sound, 0.8, 60));
}

TEST_F(Audio_SfzTests, SustainPedalHoldsAllLayers)
{
    // The pedal line belongs to the first layer only. On a piano it holds everything.
    const std::vector<float> sound = play(tones(), {
        { 60, 0.1, 0.3, 0, 100, 0.0, { { 0.1, 0.8 } } },
        { 67, 0.1, 0.3, 1 },
    }, 1.0);

    EXPECT_TRUE(sounds(sound, 0.6, 60));
    EXPECT_TRUE(sounds(sound, 0.6, 67));
    EXPECT_FALSE(sounds(sound, 0.9, 60));
    EXPECT_FALSE(sounds(sound, 0.9, 67));
}

TEST_F(Audio_SfzTests, PedalChangeLetsTheOldNotesGo)
{
    // Two layers with the same pedal lines: down, then up and down again at 0.5
    const std::vector<float> sound = play(tones(), {
        { 60, 0.1, 0.3, 0, 100, 0.0, { { 0.1, 0.5 } } },
        { 64, 0.1, 0.3, 1, 100, 0.0, { { 0.1, 0.5 } } },
        { 72, 0.5, 0.7, 0, 100, 0.0, { { 0.5, 1.0 } } },
        { 79, 0.5, 0.7, 1, 100, 0.0, { { 0.5, 1.0 } } },
    }, 1.2);

    for (int key : { 60, 64 }) {
        EXPECT_TRUE(sounds(sound, 0.4, key)) << key;
        EXPECT_FALSE(sounds(sound, 0.6, key)) << key;
    }

    for (int key : { 72, 79 }) {
        EXPECT_TRUE(sounds(sound, 0.85, key)) << key;
        EXPECT_FALSE(sounds(sound, 1.1, key)) << key;
    }
}

TEST_F(Audio_SfzTests, PedalIsDownAsLongAsOneLayerNeedsIt)
{
    const std::vector<float> sound = play(tones(), {
        { 60, 0.1, 0.3, 0, 100, 0.0, { { 0.1, 0.5 } } },
        { 64, 0.1, 0.3, 1, 100, 0.0, { { 0.1, 0.8 } } },
    }, 1.0);

    EXPECT_TRUE(sounds(sound, 0.65, 60));
    EXPECT_FALSE(sounds(sound, 0.9, 60));
}

TEST_F(Audio_SfzTests, LetRingHoldsOnlyItsOwnLayer)
{
    const Pedal ring { 0.1, 0.8, mpe::ArticulationType::LaissezVibrer };
    const std::vector<float> sound = play(tones(), {
        { 60, 0.1, 0.4, 0, 100, 0.0, { ring } },
        { 67, 0.1, 0.4, 1 },
        { 64, 0.3, 0.5, 0 }, // not down yet when the sign takes effect
    }, 1.3);

    EXPECT_TRUE(sounds(sound, 0.65, 60));
    EXPECT_FALSE(sounds(sound, 0.65, 67));
    EXPECT_FALSE(sounds(sound, 0.65, 64));
    EXPECT_FALSE(sounds(sound, 1.1, 60));
}

TEST_F(Audio_SfzTests, NewNoteEndsLetRing)
{
    const Pedal ring { 0.1, 1.0, mpe::ArticulationType::LaissezVibrer };
    const std::vector<float> sound = play(tones(), { { 60, 0.1, 0.3, 0, 100, 0.0, { ring } }, { 60, 0.5, 0.7, 1 } }, 1.2);

    EXPECT_TRUE(sounds(sound, 0.4, 60));
    EXPECT_TRUE(sounds(sound, 0.6, 60));
    EXPECT_FALSE(sounds(sound, 0.85, 60));
}

TEST_F(Audio_SfzTests, NotesKeepTheirTuning)
{
    // Also the A that the others are measured from
    for (int key : { 57, 60, 69, 72 }) {
        const std::vector<float> sound = play(tones(), {
            { key, 0.1, 1.3, 0, 100, 40.0 }, { key + 6, 0.2, 1.3, 1 }, // which does not change the one that already sounds
            { key, 1.4, 2.6 }
        }, 2.7);

        // The first note is 40 cents higher, the second one is not. Both are right to within 3 cents.
        for (const auto& [time, expected] : std::map<double, double> { { 0.7, 0.4 }, { 2.0, 0.0 } }) {
            const double right = level(sound, time, frequency(key + expected), 1.0);
            EXPECT_GT(right, 0.01) << key;
            EXPECT_GT(right, level(sound, time, frequency(key + expected + 0.03), 1.0)) << key;
            EXPECT_GT(right, level(sound, time, frequency(key + expected - 0.03), 1.0)) << key;
        }
    }
}

TEST_F(Audio_SfzTests, LouderNotesPickOtherRecordings)
{
    const std::string sfz = write("layers.sfz",
                                  "<region> sample=*sine hivel=60 pitch_keytrack=0 pitch_keycenter=69\n"
                                  "<region> sample=*sine lovel=61 pitch_keytrack=0 pitch_keycenter=69 transpose=12\n");

    const std::vector<float> sound = play(sfz, { { 60, 0.1, 0.4, 0, 40 }, { 60, 0.5, 0.8, 0, 110 } }, 1.0);

    const double low = frequency(69);
    const double high = frequency(81);
    EXPECT_GT(level(sound, 0.25, low), 10.0 * level(sound, 0.25, high));
    EXPECT_GT(level(sound, 0.65, high), 10.0 * level(sound, 0.65, low));
}

TEST_F(Audio_SfzTests, StoppingLetsEverythingGo)
{
    SfizzSynth synth({}, modularity::globalCtx());
    ASSERT_TRUE(synth.init(OutputSpec { SAMPLE_RATE, 480, 2 }, tones()));

    mpe::PlaybackData data;
    data.setupData = mpe::PlaybackSetupData(mpe::SoundId::Piano, mpe::SoundCategory::Keyboards);
    data.originEvents[microseconds(0.0)].push_back(makeEvent({ 60, 0.0, 5.0, 0, 100, 0.0, { { 0.0, 5.0 } } }));
    data.originEvents[microseconds(0.0)].push_back(makeEvent({ 60, 0.0, 6.0, 1 }));
    synth.setup(data);
    synth.setIsActive(true);

    std::vector<float> buffer(960);
    auto loudness = [&](int blocks) {
        float max = 0.f;
        for (int i = 0; i < blocks; ++i) {
            synth.process(buffer.data(), 480);
            max = std::max(max, *std::max_element(buffer.cbegin(), buffer.cend()));
        }
        return max;
    };

    EXPECT_GT(loudness(20), 0.01f);

    synth.setIsActive(false);
    synth.flushSound();
    loudness(20);
    EXPECT_LT(loudness(20), 1e-6f);

    // And it starts again
    synth.setPlaybackPosition(0);
    synth.setIsActive(true);
    EXPECT_GT(loudness(20), 0.01f);
}
