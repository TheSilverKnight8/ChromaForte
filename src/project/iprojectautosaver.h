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
#ifndef MU_PROJECT_IPROJECTAUTOSAVER_H
#define MU_PROJECT_IPROJECTAUTOSAVER_H

#include "io/path.h"

#include "modularity/imoduleinterface.h"

#include "inotationproject.h"

namespace mu::project {
class IProjectAutoSaver : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(IProjectAutoSaver)

public:
    virtual ~IProjectAutoSaver() = default;

    virtual bool projectHasUnsavedChanges(const muse::io::path_t& projectPath) const = 0;
    virtual void removeProjectUnsavedChanges(const muse::io::path_t& projectPath) = 0;

    virtual bool isAutosaveOfNewlyCreatedProject(const muse::io::path_t& projectPath) const = 0;

    //! Chromaforte: the file of a project, or where it is kept until it is saved for the first time: every new score has a
    //! place of its own, because several of them can be open
    virtual muse::io::path_t projectPath(const INotationProjectPtr& project) const = 0;
    virtual void setNewProjectPath(const INotationProjectPtr& project, const muse::io::path_t& path) = 0;

    virtual muse::io::path_t projectOriginalPath(const muse::io::path_t& projectAutoSavePath) const = 0;
    virtual muse::io::path_t projectAutoSavePath(const muse::io::path_t& projectPath) const = 0;

    static inline const std::string AUTOSAVE_SUFFIX = "autosave";
};
}

#endif // MU_PROJECT_IPROJECTAUTOSAVER_H
