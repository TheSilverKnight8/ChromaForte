/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

#include "../../iappupdater.h"

namespace mu::appshell {
//! Uses Sparkle (https://sparkle-project.org). Its settings are in the app's Info.plist; both are put in the app
//! by buildscripts/packaging/macOS/package_chromaforte.sh. An app without them has no updates.
class MacOSAppUpdater : public IAppUpdater
{
public:
    bool isAvailable() const override;

    void checkOnStartup() override;
    void checkForUpdates() override;
};
}
