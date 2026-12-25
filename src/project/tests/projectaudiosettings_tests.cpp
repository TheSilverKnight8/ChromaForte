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

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "global/io/buffer.h"

#include "audio/common/defaultpiano.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/infrastructure/mscwriter.h"

#include "project/internal/projectaudiosettings.h"

#include "playback/tests/mocks/playbackconfigurationmock.h"

using ::testing::NiceMock;
using ::testing::ReturnRef;

using namespace muse;
using namespace muse::audio;
using namespace mu::engraving;

namespace mu::project {
//! Which scores get Salamander Grand instead of MuseScore's basic piano (docs/decisions.md, Stage 5)
class Project_AudioSettingsTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto playbackConfiguration = std::make_shared<NiceMock<playback::PlaybackConfigurationMock> >();
        ON_CALL(*playbackConfiguration, compatMuseSoundsProfileName()).WillByDefault(ReturnRef(m_profileName));
        ON_CALL(*playbackConfiguration, museSoundsProfileName()).WillByDefault(ReturnRef(m_profileName));
        modularity::globalIoc()->registerExport<playback::IPlaybackConfiguration>("tests", playbackConfiguration);
    }

    void TearDown() override
    {
        modularity::globalIoc()->unregister<playback::IPlaybackConfiguration>("tests");
    }

    static const InstrumentTrackId& trackId()
    {
        static const InstrumentTrackId id { ID(1), u"piano" };
        return id;
    }

    static QJsonObject sound(const QString& id, const QString& type = "fluid_soundfont")
    {
        return { { "resourceMeta", QJsonObject {
                       { "id", id }, { "type", type }, { "vendor", "Fluid" }, { "hasNativeEditorSupport", false }
                   } } };
    }

    //! The audio settings of a score with one instrument
    static QJsonObject settings(const QJsonObject& input)
    {
        return {
            { "activeSoundProfile", "MuseScore Basic" },
            { "tracks", QJsonArray { QJsonObject { { "partId", "1" }, { "instrumentId", "piano" }, { "in", input }, { "out", QJsonObject() } } } }
        };
    }

    static std::shared_ptr<ProjectAudioSettings> read(const QJsonObject& settings)
    {
        ByteArray file;
        {
            io::Buffer buffer(&file);
            MscWriter::Params params;
            params.device = &buffer;
            params.filePath = "test.mscz";
            params.mode = MscIoMode::Zip;
            MscWriter writer(params);
            EXPECT_TRUE(writer.open());
            writer.writeAudioSettingsJsonFile(ByteArray::fromQByteArray(QJsonDocument(settings).toJson()));
        }

        return read(file);
    }

    static std::shared_ptr<ProjectAudioSettings> read(ByteArray& file)
    {
        io::Buffer buffer(&file);
        MscReader::Params params;
        params.device = &buffer;
        params.filePath = "test.mscz";
        params.mode = MscIoMode::Zip;
        MscReader reader(params);
        EXPECT_TRUE(reader.open());

        std::shared_ptr<ProjectAudioSettings> result(new ProjectAudioSettings(modularity::globalCtx()));
        EXPECT_TRUE(result->read(reader));
        return result;
    }

    static std::shared_ptr<ProjectAudioSettings> saveAndRead(ProjectAudioSettings& settings)
    {
        ByteArray file;
        {
            io::Buffer buffer(&file);
            MscWriter::Params params;
            params.device = &buffer;
            params.filePath = "test.mscz";
            params.mode = MscIoMode::Zip;
            MscWriter writer(params);
            EXPECT_TRUE(writer.open());
            EXPECT_TRUE(settings.write(writer, nullptr));
        }

        return read(file);
    }

    static AudioResourceId soundOf(const std::shared_ptr<ProjectAudioSettings>& settings)
    {
        return settings->trackInputParams(trackId()).resourceMeta.id;
    }

    const playback::SoundProfileName m_profileName { u"MuseSounds" };
};

TEST_F(Project_AudioSettingsTests, BasicSoundIsChosenAgain)
{
    // The player then chooses by instrument: Salamander Grand for a piano, the basic sound for others
    for (const QString& id : { "MS Basic", "MuseScore_General" }) {
        const auto result = read(settings(sound(id)));
        EXPECT_FALSE(result->trackInputParams(trackId()).isValid()) << id.toStdString();
        EXPECT_TRUE(muse::contains(result->allTrackInputParams(), trackId())) << id.toStdString();
        EXPECT_TRUE(result->hasAnyAudioSettings());
    }
}

TEST_F(Project_AudioSettingsTests, BasicGrandPianoIsReplaced)
{
    for (const QString& id : { "MS Basic\\0\\0", "MuseScore_General\\0\\0" }) {
        const auto result = read(settings(sound(id)));
        EXPECT_EQ(result->trackInputParams(trackId()).resourceMeta, defaultPianoResourceMeta()) << id.toStdString();
    }
}

TEST_F(Project_AudioSettingsTests, OtherSoundsStay)
{
    for (const QString& id : { "MS Basic\\0\\6", "MS Basic\\17\\0", "My Piano", "My Piano\\0\\0" }) {
        EXPECT_EQ(soundOf(read(settings(sound(id)))), id.toStdString());
    }

    EXPECT_EQ(soundOf(read(settings(sound("167", "muse_sampler_sound_pack")))), "167");
    EXPECT_EQ(soundOf(read(settings(sound("MS Basic", "vst_plugin")))), "MS Basic");
}

TEST_F(Project_AudioSettingsTests, SavedChoiceOfTheBasicSoundStays)
{
    for (const std::string& id : { "MS Basic", "MS Basic\\0\\0" }) {
        const auto opened = read(settings(sound("MS Basic")));

        // As the Mixer does it
        AudioInputParams chosen;
        chosen.resourceMeta = makeSoundFontResourceMeta("MS Basic");
        chosen.resourceMeta.id = id;
        opened->setTrackInputParams(trackId(), chosen);

        EXPECT_EQ(soundOf(saveAndRead(*opened)), id);
    }
}

TEST_F(Project_AudioSettingsTests, SavingBeforeTheSoundIsChosenChangesNothing)
{
    const auto opened = read(settings(sound("MS Basic")));
    const auto again = saveAndRead(*opened);

    EXPECT_FALSE(again->trackInputParams(trackId()).isValid());
    EXPECT_TRUE(muse::contains(again->allTrackInputParams(), trackId()));
}
}
