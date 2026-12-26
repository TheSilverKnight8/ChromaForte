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
#ifndef MU_APPSHELL_IAPPUPDATER_H
#define MU_APPSHELL_IAPPUPDATER_H

#include "modularity/imoduleinterface.h"

namespace mu::appshell {
//! Looks for a newer Chromaforte, and installs it when the user says so
class IAppUpdater : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IAppUpdater)

public:
    virtual ~IAppUpdater() = default;

    virtual bool isAvailable() const = 0;

    //! Looks for an update. Says nothing when there is none.
    virtual void checkOnStartup() = 0;
    //! Looks for an update. Also tells when there is none.
    virtual void checkForUpdates() = 0;
};

class AppUpdaterStub : public IAppUpdater
{
public:
    bool isAvailable() const override { return false; }
    void checkOnStartup() override {}
    void checkForUpdates() override {}
};
}

#endif // MU_APPSHELL_IAPPUPDATER_H
