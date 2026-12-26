/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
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
#pragma once

#include <gmock/gmock.h>

#include "extensions/iextensionsprovider.h"

namespace muse::extensions {
class ExtensionsProviderMock : public IExtensionsProvider
{
public:
    MOCK_METHOD(void, reloadExtensions, (), (override));

    MOCK_METHOD(ManifestList, manifestList, (Filter), (const, override));
    MOCK_METHOD(async::Notification, manifestListChanged, (), (const, override));

    MOCK_METHOD(bool, exists, (const Uri&), (const, override));
    MOCK_METHOD(const Manifest&, manifest, (const Uri&), (const, override));
    MOCK_METHOD(async::Channel<Manifest>, manifestChanged, (), (const, override));
    MOCK_METHOD(Action, action, (const UriQuery&), (const, override));

    MOCK_METHOD(KnownCategories, knownCategories, (), (const, override));

    MOCK_METHOD(Ret, perform, (const UriQuery&), (override));
    MOCK_METHOD(Ret, run, (const UriQuery&), (override));

    MOCK_METHOD(Ret, setExecPoint, (const Uri&, const ExecPointName&), (override));
    MOCK_METHOD(std::vector<ExecPoint>, execPoints, (const Uri&), (const, override));
    MOCK_METHOD(Ret, performPoint, (const ExecPointName&), (override));
    MOCK_METHOD(void, performPointAsync, (const ExecPointName&), (override));
};
}
