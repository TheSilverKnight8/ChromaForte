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

#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "global/io/path.h"
#include "global/modularity/ioc.h"
#include "midi/imidioutport.h"

#include "../abstractsynthesizer.h"
#include "../fluidsynth/fluidsequencer.h"

namespace sfz {
class Sfizz;
}

namespace muse::audio::synth {
//! Plays a piano in the SFZ format (SPEC.md, section 4).
//!
//! The events come from the same sequencer as those of FluidSynth, one MIDI channel per layer.
//! An SFZ piano is one keyboard with one set of pedals, so the layers are brought together here:
//! a key is down as long as one of the layers holds it, and a pedal as long as one of them has it down.
class SfizzSynth : public AbstractSynthesizer
{
    ContextInject<midi::IMidiOutPort> midiOutPort = { this };

public:
    SfizzSynth(const audio::AudioSourceParams& params, const modularity::ContextPtr& iocCtx);
    ~SfizzSynth() override;

    Ret init(const OutputSpec& spec, const io::path_t& sfzPath);

    std::string name() const override;
    AudioSourceType type() const override;
    bool isValid() const override;

    void setupSound(const mpe::PlaybackSetupData& setupData) override;
    void setupEvents(const mpe::PlaybackData& playbackData) override;
    const mpe::PlaybackData& playbackData() const override;

    void flushSound() override;

    bool isActive() const override;
    void setIsActive(const bool isActive) override;

    msecs_t playbackPosition() const override;
    void setPlaybackPosition(const msecs_t newPosition) override;

    unsigned int audioChannelsCount() const override;
    samples_t process(float* buffer, samples_t samplesPerChannel) override;
    async::Channel<unsigned int> audioChannelsCountChanged() const override;
    void setOutputSpec(const OutputSpec& spec) override;

private:
    static constexpr size_t KEY_COUNT = 128;
    static constexpr size_t CHANNEL_COUNT = 16;

    struct Key {
        std::array<int, CHANNEL_COUNT> holders {}; // number of notes that hold it, in each layer
        std::array<bool, CHANNEL_COUNT> isRinging {}; // held on by a "let ring" sign in this layer
        bool isOutdated = false; // struck before the score was changed, so its end may never come
        double tuning = 0.0; // in cents

        // At the current moment
        bool isStruck = false;
        std::array<int, CHANNEL_COUNT> newHolders {};
        int velocity = 0;
        double newTuning = 0.0;

        bool isHeld() const;
        void letGo();
    };

    struct Pedal {
        int controller = 0;
        std::array<bool, CHANNEL_COUNT> channels {}; // where it is down
        std::array<bool, CHANNEL_COUNT> pressed {}; // where it goes down at the current moment
        bool isDown = false;
    };

    void updateRenderingMode(const RenderMode mode) override;

    void handleSequence(const FluidSequencer::EventSequence& sequence, int delay);
    void strikeKey(int keyIdx, int delay);
    void updateKey(int keyIdx, int delay);
    void sendNoteOff(int keyIdx, int delay);
    void setTuning(double cents);
    void handlePedalEvent(Pedal& pedal, const midi::Event& event, int delay);
    void pressPedal(Pedal& pedal, int delay);
    void updatePedal(Pedal& pedal, int delay);
    void startRinging();
    void stopRinging(size_t channel, int delay);
    void setPitchBend(uint32_t bend, int delay);

    void releaseEverything();
    void sendToMidiOut(const midi::Event& event);
    void sendReleaseToMidiOut();

    float readBendRange(const char* address) const;

    std::unique_ptr<sfz::Sfizz> m_sfizz;
    bool m_isLoaded = false;

    OutputSpec m_outputSpec;
    std::shared_ptr<midi::IMidiOutPort> m_midiOutPort;
    async::Channel<unsigned int> m_streamsCountChanged;

    FluidSequencer m_sequencer;
    std::atomic<bool> m_releaseRequested = false;
    std::atomic<bool> m_scoreChanged = false;

    std::array<Key, KEY_COUNT> m_keys;
    std::vector<int> m_struckKeys;
    Pedal m_sustainPedal;
    std::array<bool, CHANNEL_COUNT> m_startsRinging {}; // at the current moment
    double m_tuning = 0.0; // in cents, used by what starts to sound

    float m_bendUp = 0.f; // in cents
    float m_bendDown = 0.f;

    std::vector<float> m_left;
    std::vector<float> m_right;
};

using SfizzSynthPtr = std::shared_ptr<SfizzSynth>;
}
