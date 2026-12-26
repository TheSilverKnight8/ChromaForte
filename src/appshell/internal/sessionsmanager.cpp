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

#include "sessionsmanager.h"

#include "containers.h"

using namespace mu::appshell;
using namespace muse;
using namespace muse::actions;

void SessionsManager::init()
{
    update();

    globalContext()->openProjectsChanged().onNotify(this, [this]() {
        update();

        for (const project::INotationProjectPtr& project : globalContext()->openProjects()) {
            project->pathChanged().onNotify(this, [this]() {
                update();
            }, Asyncable::Mode::SetReplace);
        }
    });
}

void SessionsManager::deinit()
{
    bool isLastContext = multiwindowsProvider()->windowCount() == 1;
    if (!isLastContext) {
        return;
    }

    if (configuration()->startupModeType() != StartupModeType::ContinueLastSession) {
        reset();
    }
}

bool SessionsManager::hasProjectsForRestore()
{
    return !configuration()->sessionProjectsPaths().empty();
}

void SessionsManager::restore()
{
    io::paths_t projects = configuration()->sessionProjectsPaths();
    if (projects.empty()) {
        return;
    }

    for (const muse::io::path_t& path : projects) {
        dispatcher()->dispatch("file-open", ActionData::make_arg1<QUrl>(path.toQUrl()));
    }
}

void SessionsManager::reset()
{
    configuration()->setSessionProjectsPaths({});
}

void SessionsManager::update()
{
    io::paths_t paths;
    for (const project::INotationProjectPtr& project : globalContext()->openProjects()) {
        paths.push_back(projectAutoSaver()->projectPath(project));
    }

    for (const muse::io::path_t& path : m_openedProjectsPaths) {
        if (!muse::contains(paths, path)) {
            removeProjectFromSession(path);
        }
    }

    for (const muse::io::path_t& path : paths) {
        if (!muse::contains(m_openedProjectsPaths, path)) {
            addProjectToSession(path);
        }
    }

    m_openedProjectsPaths = paths;
}

void SessionsManager::removeProjectFromSession(const muse::io::path_t& projectPath)
{
    io::paths_t projects = configuration()->sessionProjectsPaths();
    if (projects.empty()) {
        return;
    }

    projects.erase(std::remove(projects.begin(), projects.end(), projectPath), projects.end());
    configuration()->setSessionProjectsPaths(projects);
}

void SessionsManager::addProjectToSession(const muse::io::path_t& projectPath)
{
    io::paths_t projects = configuration()->sessionProjectsPaths();

    if (std::find(projects.begin(), projects.end(), projectPath) == projects.end()) {
        projects.push_back(projectPath);
    }

    configuration()->setSessionProjectsPaths(projects);
}
