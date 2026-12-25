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


#include "sfizzsynth.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <sfizz.hpp>

#include "audio/common/audioerrors.h"

#include "log.h"

using namespace muse;
using namespace muse::midi;
using namespace muse::audio;
using namespace muse::audio::synth;
using namespace muse::mpe;

static constexpr unsigned int AUDIO_CHANNELS_COUNT = 2;
static constexpr samples_t BLOCK_SIZE = 1024;

//! With the pedal down notes ring for a long time, so this is the most that sfizz allows
static constexpr int VOICE_COUNT = 256;

static constexpr int PEDAL_UP = 0;
static constexpr int PEDAL_DOWN = 127;
static constexpr int PEDAL_THRESHOLD = 64; // the middle, as in the MIDI standard and in FluidSynth

static constexpr double PITCH_BEND_CENTER = 8192.0;
static constexpr double PITCH_BEND_RANGE = 2400.0; // in cents, see FluidSequencer::pitchBendLevel

SfizzSynth::SfizzSynth(const AudioSourceParams& params, const modularity::ContextPtr& iocCtx)
    : AbstractSynthesizer(params, iocCtx),
    m_sfizz(std::make_unique<sfz::Sfizz>()),
    m_left(BLOCK_SIZE),
    m_right(BLOCK_SIZE)
{
    m_midiOutPort = midiOutPort();
    m_struckKeys.reserve(KEY_COUNT);
    m_sustainPedal.controller = SUSTAIN_PEDAL_CONTROLLER;
}

SfizzSynth::~SfizzSynth() = default;

Ret SfizzSynth::init(const OutputSpec& spec, const io::path_t& sfzPath)
{
    m_outputSpec = spec;

    m_sfizz->setSamplesPerBlock(static_cast<int>(BLOCK_SIZE));
    m_sfizz->setSampleRate(static_cast<float>(spec.sampleRate));
    m_sfizz->setNumVoices(VOICE_COUNT);

    m_isLoaded = m_sfizz->loadSfzFile(sfzPath.toStdString()) && m_sfizz->getNumRegions() > 0;
    if (!m_isLoaded) {
        LOGE() << "failed load sfz: " << sfzPath;
        return make_ret(Err::SoundFontFailedLoad);
    }

    m_bendUp = readBendRange("/region0/bend_up");
    m_bendDown = readBendRange("/region0/bend_down");

    updateRenderingMode(currentRenderMode());

    m_sequencer.setOnOffStreamFlushed([this]() {
        m_releaseRequested = true;
    });

    m_sequencer.setOnMainStreamFlushed([this]() {
        m_scoreChanged = true;
    });

    LOGI() << "success load sfz: " << sfzPath << ", regions: " << m_sfizz->getNumRegions();

    return make_ok();
}

float SfizzSynth::readBendRange(const char* address) const
{
    float result = 0.f;

    sfz::Sfizz::ClientPtr client = sfz::Sfizz::createClient(&result);
    sfz::Sfizz::setReceiveCallback(*client, [](void* data, int, const char*, const char* sig, const sfizz_arg_t* args) {
        if (sig[0] == 'f') {
            *static_cast<float*>(data) = args[0].f;
        }
    });

    m_sfizz->sendMessage(*client, 0, address, "", nullptr);

    return result;
}

std::string SfizzSynth::name() const
{
    return "Sfizz";
}

AudioSourceType SfizzSynth::type() const
{
    // For the rest of the app an .sfz file is one of the SoundFonts
    return AudioSourceType::Fluid;
}

bool SfizzSynth::isValid() const
{
    return m_isLoaded;
}

void SfizzSynth::updateRenderingMode(const RenderMode mode)
{
    // When exporting, wait until the recordings are read, however long it takes
    if (mode == RenderMode::OfflineMode) {
        m_sfizz->enableFreeWheeling();
    } else {
        m_sfizz->disableFreeWheeling();
    }
}

void SfizzSynth::setupSound(const PlaybackSetupData& setupData)
{
    // The loudness is always that of the strike: a piano note cannot change it afterwards
    m_sequencer.init(setupData, midi::Program(0, 0), false /* useDynamicEvents */);
}

void SfizzSynth::setupEvents(const mpe::PlaybackData& playbackData)
{
    m_sequencer.load(playbackData);
}

const mpe::PlaybackData& SfizzSynth::playbackData() const
{
    return m_sequencer.playbackData();
}

void SfizzSynth::flushSound()
{
    m_sequencer.flushOffstream();
    m_releaseRequested = true;
}

bool SfizzSynth::isActive() const
{
    return m_sequencer.isActive();
}

void SfizzSynth::setIsActive(const bool isActive)
{
    m_sequencer.setActive(isActive);
}

msecs_t SfizzSynth::playbackPosition() const
{
    return m_sequencer.playbackPosition();
}

void SfizzSynth::setPlaybackPosition(const msecs_t newPosition)
{
    m_sequencer.setPlaybackPosition(newPosition);
}

unsigned int SfizzSynth::audioChannelsCount() const
{
    return AUDIO_CHANNELS_COUNT;
}

async::Channel<unsigned int> SfizzSynth::audioChannelsCountChanged() const
{
    return m_streamsCountChanged;
}

void SfizzSynth::setOutputSpec(const OutputSpec& spec)
{
    if (m_outputSpec == spec) {
        return;
    }

    m_outputSpec = spec;
    m_sfizz->setSampleRate(static_cast<float>(spec.sampleRate));
}

samples_t SfizzSynth::process(float* buffer, samples_t samplesPerChannel)
{
    IF_ASSERT_FAILED(samplesPerChannel > 0) {
        return 0;
    }

    if (m_releaseRequested.exchange(false)) {
        releaseEverything();
    }

    if (m_scoreChanged.exchange(false)) {
        for (Key& key : m_keys) {
            key.isOutdated = key.isHeld();
        }
    }

    const msecs_t nextMsecs = samplesToMsecs(samplesPerChannel, m_outputSpec.sampleRate);
    const FluidSequencer::EventSequenceMap sequences = m_sequencer.movePlaybackForward(nextMsecs);

    auto sequenceIt = sequences.cbegin();
    samples_t sequencePos = 0;

    for (samples_t blockPos = 0; blockPos < samplesPerChannel; blockPos += BLOCK_SIZE) {
        const samples_t blockSize = std::min(BLOCK_SIZE, samplesPerChannel - blockPos);
        const bool isLastBlock = blockPos + blockSize >= samplesPerChannel;

        while (sequenceIt != sequences.cend() && (isLastBlock || sequencePos < blockPos + blockSize)) {
            handleSequence(sequenceIt->second, static_cast<int>(std::min(sequencePos - blockPos, blockSize - 1)));

            const msecs_t time = sequenceIt->first;
            if (++sequenceIt != sequences.cend()) {
                sequencePos += microSecsToSamples(sequenceIt->first - time, m_outputSpec.sampleRate);
            }
        }

        float* outputs[AUDIO_CHANNELS_COUNT] = { m_left.data(), m_right.data() };
        m_sfizz->renderBlock(outputs, blockSize);

        float* out = buffer + blockPos * AUDIO_CHANNELS_COUNT;
        for (samples_t i = 0; i < blockSize; ++i) {
            *out++ = m_left[i];
            *out++ = m_right[i];
        }
    }

    return samplesPerChannel;
}

void SfizzSynth::handleSequence(const FluidSequencer::EventSequence& sequence, int delay)
{
    // All of this happens at one moment. First the old keys and pedals go up, then the new ones down,
    // so that it does not matter which layer comes first.

    for (const FluidSequencer::EventType& eventType : sequence) {
        const midi::Event& event = std::get<midi::Event>(eventType);

        switch (event.opcode()) {
        case Event::Opcode::NoteOn: {
            Key& key = m_keys[event.note()];
            if (!key.isStruck) {
                key.isStruck = true;
                m_struckKeys.push_back(event.note());
            }

            ++key.newHolders[event.channel()];
            key.velocity = std::max(key.velocity, static_cast<int>(event.velocity7()));

            key.newTuning = event.pitchTuningCents();
        } break;
        case Event::Opcode::NoteOff: {
            Key& key = m_keys[event.note()];
            if (key.holders[event.channel()] > 0) {
                --key.holders[event.channel()];
                updateKey(event.note(), delay);
            } else if (key.isOutdated) {
                updateKey(event.note(), delay);
            } else if (key.newHolders[event.channel()] > 0) {
                --key.newHolders[event.channel()]; // a note without length
            }
        } break;
        case Event::Opcode::ControlChange: {
            if (event.index() == m_sustainPedal.controller) {
                handlePedalEvent(m_sustainPedal, event, delay);
            } else if (event.index() == midi::SOSTENUTO_PEDAL_CONTROLLER) {
                // What the sequencer sends for a "let ring" sign. The pedal itself would hold the keys of all layers.
                if (event.data7() >= PEDAL_THRESHOLD) {
                    m_startsRinging[event.channel()] = true;
                } else {
                    stopRinging(event.channel(), delay);
                }
            } else if (event.index() != EXPRESSION_CONTROLLER) {
                m_sfizz->cc(delay, event.index(), event.data7());
            }
        } break;
        case Event::Opcode::PitchBend: {
            setPitchBend(event.pitchBend14(), delay);
        } break;
        default:
            break;
        }

        sendToMidiOut(event);
    }

    for (int keyIdx : m_struckKeys) {
        strikeKey(keyIdx, delay);
    }

    m_struckKeys.clear();

    startRinging();
    pressPedal(m_sustainPedal, delay);
}

//! Layers that strike the same key at the same moment strike it once, as loud as the loudest of them
void SfizzSynth::strikeKey(int keyIdx, int delay)
{
    Key& key = m_keys[keyIdx];

    if (key.isHeld()) {
        // Another layer still holds it. It has to go up before it can be struck again.
        sendNoteOff(keyIdx, delay);
    }

    key.tuning = key.newTuning;
    setTuning(key.tuning);
    m_sfizz->noteOn(delay, keyIdx, std::max(key.velocity, 1));

    if (key.isOutdated) {
        key.letGo();
    }

    key.isRinging.fill(false);

    for (size_t channel = 0; channel < CHANNEL_COUNT; ++channel) {
        key.holders[channel] += key.newHolders[channel];
    }

    if (!key.isHeld()) {
        sendNoteOff(keyIdx, delay);
    }

    key.isStruck = false;
    key.newHolders.fill(0);
    key.velocity = 0;
}

//! To be called after a layer has let go of a key
void SfizzSynth::updateKey(int keyIdx, int delay)
{
    Key& key = m_keys[keyIdx];

    if (key.isOutdated) {
        key.letGo();
    }

    if (!key.isHeld()) {
        sendNoteOff(keyIdx, delay);
    }
}

void SfizzSynth::startRinging()
{
    for (size_t channel = 0; channel < CHANNEL_COUNT; ++channel) {
        if (!m_startsRinging[channel]) {
            continue;
        }

        m_startsRinging[channel] = false;

        for (Key& key : m_keys) {
            if (key.holders[channel] > 0) {
                key.isRinging[channel] = true;
            }
        }
    }
}

void SfizzSynth::stopRinging(size_t channel, int delay)
{
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        if (m_keys[i].isRinging[channel]) {
            m_keys[i].isRinging[channel] = false;
            updateKey(static_cast<int>(i), delay);
        }
    }
}

bool SfizzSynth::Key::isHeld() const
{
    return muse::contains(isRinging, true)
           || std::any_of(holders.cbegin(), holders.cend(), [](int count) { return count > 0; });
}

void SfizzSynth::Key::letGo()
{
    holders.fill(0);
    isRinging.fill(false);
    isOutdated = false;
}

void SfizzSynth::handlePedalEvent(Pedal& pedal, const midi::Event& event, int delay)
{
    const size_t channel = event.channel();

    if (event.data7() >= PEDAL_THRESHOLD) {
        pedal.pressed[channel] = true;
    } else {
        pedal.channels[channel] = false;
        updatePedal(pedal, delay);
    }
}

void SfizzSynth::pressPedal(Pedal& pedal, int delay)
{
    for (size_t channel = 0; channel < CHANNEL_COUNT; ++channel) {
        if (pedal.pressed[channel]) {
            pedal.channels[channel] = true;
            pedal.pressed[channel] = false;
        }
    }

    updatePedal(pedal, delay);
}

void SfizzSynth::updatePedal(Pedal& pedal, int delay)
{
    const bool isDown = muse::contains(pedal.channels, true);

    // Only real changes, as the pedal itself can be heard
    if (pedal.isDown != isDown) {
        pedal.isDown = isDown;
        m_sfizz->cc(delay, pedal.controller, isDown ? PEDAL_DOWN : PEDAL_UP);
    }
}

void SfizzSynth::setPitchBend(uint32_t bend, int delay)
{
    const double cents = (bend - PITCH_BEND_CENTER) / PITCH_BEND_CENTER * PITCH_BEND_RANGE;
    const double range = std::abs(cents < 0.0 ? m_bendDown : m_bendUp); // that of the file
    const double value = range > 0.0 ? cents / range : 0.0;

    m_sfizz->hdPitchWheel(delay, static_cast<float>(std::clamp(value, -1.0, 1.0)));
}

void SfizzSynth::sendNoteOff(int keyIdx, int delay)
{
    setTuning(m_keys[keyIdx].tuning); // for the sounds of the release
    m_sfizz->noteOff(delay, keyIdx, 0);
}

//! Whatever starts to sound takes the tuning of that moment and keeps it
void SfizzSynth::setTuning(double cents)
{
    static constexpr double REFERENCE_FREQUENCY = 440.0;

    if (!RealIsEqual(m_tuning, cents)) {
        m_tuning = cents;
        m_sfizz->setTuningFrequency(static_cast<float>(REFERENCE_FREQUENCY * std::exp2(cents / 1200.0)));
    }
}

void SfizzSynth::releaseEverything()
{
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        if (m_keys[i].isHeld()) {
            m_keys[i].letGo();
            sendNoteOff(static_cast<int>(i), 0);
        }
    }

    m_sustainPedal.channels.fill(false);
    updatePedal(m_sustainPedal, 0);

    m_sfizz->hdPitchWheel(0, 0.f);

    sendReleaseToMidiOut();
}

//! As FluidSynth does it: each staff has its own channel
void SfizzSynth::sendToMidiOut(const midi::Event& event)
{
    const int staff = m_sequencer.lastStaff();
    if (!m_midiOutPort || staff < 0) {
        return;
    }

    midi::Event staffEvent(event);
    staffEvent.setChannel(staff % 16);
    m_midiOutPort->sendEvent(staffEvent);
}

void SfizzSynth::sendReleaseToMidiOut()
{
    if (!m_midiOutPort || !m_midiOutPort->isConnected()) {
        return;
    }

    static constexpr int ALL_NOTES_OFF_CONTROLLER = 123;

    for (int controller : { ALL_NOTES_OFF_CONTROLLER, SUSTAIN_PEDAL_CONTROLLER, SOSTENUTO_PEDAL_CONTROLLER }) {
        midi::Event event(Event::Opcode::ControlChange, Event::MessageType::ChannelVoice20);
        event.setIndex(controller);
        event.setData(0);
        sendToMidiOut(event);
    }

    midi::Event event(Event::Opcode::PitchBend, Event::MessageType::ChannelVoice20);
    event.setData(0x80000000);
    sendToMidiOut(event);
}
