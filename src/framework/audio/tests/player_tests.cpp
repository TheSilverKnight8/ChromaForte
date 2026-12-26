/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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
#include <gmock/gmock.h>

#include <vector>

#include "global/modularity/ioc.h"

#include "audio/common/audiosanitizer.h"
#include "audio/common/rpc/rpcpacker.h"
#include "audio/main/internal/player.h"

#include "mocks/rpcchannelmock.h"

using ::testing::_;
using ::testing::Invoke;
using ::testing::NiceMock;

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::rpc;

namespace muse::audio {
//! Chromaforte: scores are switched in one window, so players come and go while the engine still answers
class Audio_PlayerTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        AudioSanitizer::setupMainThread();

        m_channel = std::make_shared<NiceMock<RpcChannelMock> >();
        ON_CALL(*m_channel, send(_, _)).WillByDefault(Invoke([this](const Msg& msg, const Handler& onResponse) {
            m_requests.push_back({ msg, onResponse });
        }));

        modularity::ioc(modularity::globalCtx())->registerExport<IRpcChannel>("player_tests", m_channel);
    }

    void TearDown() override
    {
        modularity::ioc(modularity::globalCtx())->unregister<IRpcChannel>("player_tests");
    }

    void answerAll()
    {
        const StreamId streamId = 1;

        for (const Request& request : m_requests) {
            if (request.msg.method == Method::GetPlaybackStatus) {
                request.onResponse(make_response(request.msg, RpcPacker::pack(PlaybackStatus::Running, streamId)));
            } else if (request.msg.method == Method::GetPlaybackPosition) {
                request.onResponse(make_response(request.msg, RpcPacker::pack(secs_t(2.0), streamId)));
            }
        }
    }

    struct Request {
        Msg msg;
        Handler onResponse;
    };

    std::vector<Request> m_requests;
    std::shared_ptr<NiceMock<RpcChannelMock> > m_channel;
};

TEST_F(Audio_PlayerTests, Answers_SetTheState)
{
    auto player = std::make_shared<Player>(0, modularity::globalCtx());
    player->init();
    ASSERT_EQ(m_requests.size(), 2u);

    EXPECT_CALL(*m_channel, addStream(_)).Times(2);
    answerAll();

    EXPECT_EQ(player->playbackStatus(), PlaybackStatus::Running);
    EXPECT_EQ(player->playbackPosition(), secs_t(2.0));
}

TEST_F(Audio_PlayerTests, AnswersAfterThePlayerIsGone_AreIgnored)
{
    auto player = std::make_shared<Player>(0, modularity::globalCtx());
    player->init();
    ASSERT_EQ(m_requests.size(), 2u);

    player.reset();

    EXPECT_CALL(*m_channel, addStream(_)).Times(0);
    answerAll();
}
}
