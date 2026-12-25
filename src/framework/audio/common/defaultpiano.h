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

#include "mpe/playbacksetupdata.h"

#include "audiotypes.h"
#include "soundfonttypes.h"

namespace muse::audio {
//! The piano that is used unless another sound is chosen (SPEC.md, section 4)
inline const std::string DEFAULT_PIANO_NAME("Salamander Grand");

//! The pianos that it stands for. Electric, honky-tonk and toy pianos have sounds of their own.
inline const std::vector<mpe::PlaybackSetupData> ACOUSTIC_PIANOS {
    { mpe::SoundId::Piano, mpe::SoundCategory::Keyboards },
    { mpe::SoundId::Piano, mpe::SoundCategory::Keyboards, { mpe::SoundSubCategory::Grand } },
    { mpe::SoundId::Piano, mpe::SoundCategory::Keyboards, { mpe::SoundSubCategory::Upright } },
};

inline bool isAcousticPiano(const mpe::PlaybackSetupData& setupData)
{
    return muse::contains(ACOUSTIC_PIANOS, setupData);
}

//! A SoundFont as a whole, "Choose automatically" in the Mixer
inline AudioResourceMeta makeSoundFontResourceMeta(const std::string& soundFontName)
{
    AudioResourceMeta result;
    result.id = soundFontName;
    result.type = AudioResourceType::FluidSoundfont;
    result.vendor = "Fluid";
    result.attributes = {
        { PLAYBACK_SETUP_DATA_ATTRIBUTE, mpe::GENERIC_SETUP_DATA_STRING },
        { synth::SOUNDFONT_NAME_ATTRIBUTE, String::fromStdString(soundFontName) }
    };
    result.hasNativeEditorSupport = false;

    return result;
}

inline AudioResourceMeta defaultPianoResourceMeta()
{
    return makeSoundFontResourceMeta(DEFAULT_PIANO_NAME);
}
}
