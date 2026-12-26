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
#include "globalcontext.h"

#include <algorithm>

#include "notation/imasternotation.h"

using namespace mu::context;
using namespace mu::project;
using namespace mu::notation;
using namespace muse::async;

GlobalContext::GlobalContext()
{
    m_playbackState = std::make_shared<PlaybackState>();
}

void GlobalContext::setCurrentProject(const INotationProjectPtr& project)
{
    if (m_currentProject == project) {
        return;
    }

    const std::vector<OpenProject> before = m_openProjects; // they are deleted after everyone knows about it
    bool isListChanged = false;
    if (!project) {
        isListChanged = !m_openProjects.empty();
        m_openProjects.clear();
    } else if (find(project) == m_openProjects.end()) {
        isListChanged = true;
        m_openProjects.push_back({ project, project->masterNotation()->notation() });
    }

    doSetCurrentProject(project);

    if (isListChanged) {
        m_openProjectsChanged.notify();
    }
    m_currentProjectChanged.notify();
    m_currentNotationChanged.notify();
}

//! The part that was open in its tab is shown again
void GlobalContext::doSetCurrentProject(const INotationProjectPtr& project)
{
    INotationPtr notation = project ? find(project)->notation.lock() : nullptr;
    if (project && (!notation || !notation->isOpen())) {
        notation = project->masterNotation()->notation();
    }

    m_currentProject = project;
    doSetCurrentNotation(notation);
}

std::vector<INotationProjectPtr> GlobalContext::openProjects() const
{
    std::vector<INotationProjectPtr> result;
    for (const OpenProject& open : m_openProjects) {
        result.push_back(open.project);
    }
    return result;
}

Notification GlobalContext::openProjectsChanged() const
{
    return m_openProjectsChanged;
}

void GlobalContext::closeProject(const INotationProjectPtr& project)
{
    const auto it = find(project);
    if (it == m_openProjects.end()) {
        return;
    }

    const OpenProject closed = *it; // is deleted after everyone knows about it
    const auto next = m_openProjects.erase(it);

    const bool wasCurrent = m_currentProject == closed.project;
    if (wasCurrent) {
        if (m_openProjects.empty()) {
            doSetCurrentProject(nullptr);
        } else {
            doSetCurrentProject(next != m_openProjects.end() ? next->project : m_openProjects.back().project);
        }
    }

    m_openProjectsChanged.notify();
    if (wasCurrent) {
        m_currentProjectChanged.notify();
        m_currentNotationChanged.notify();
    }
}

std::vector<GlobalContext::OpenProject>::iterator GlobalContext::find(const INotationProjectPtr& project)
{
    return std::find_if(m_openProjects.begin(), m_openProjects.end(), [&project](const OpenProject& open) {
        return open.project == project;
    });
}

INotationProjectPtr GlobalContext::currentProject() const
{
    return m_currentProject;
}

Notification GlobalContext::currentProjectChanged() const
{
    return m_currentProjectChanged;
}

IMasterNotationPtr GlobalContext::currentMasterNotation() const
{
    return m_currentProject ? m_currentProject->masterNotation() : nullptr;
}

Notification GlobalContext::currentMasterNotationChanged() const
{
    //! NOTE Same as project
    return m_currentProjectChanged;
}

void GlobalContext::setCurrentNotation(const INotationPtr& notation)
{
    if (m_currentNotation == notation) {
        return;
    }

    doSetCurrentNotation(notation);
    m_currentNotationChanged.notify();
}

INotationPtr GlobalContext::currentNotation() const
{
    return m_currentNotation;
}

Notification GlobalContext::currentNotationChanged() const
{
    return m_currentNotationChanged;
}

void GlobalContext::doSetCurrentNotation(const INotationPtr& notation)
{
    if (m_currentNotation == notation) {
        return;
    }

    m_currentNotation = notation;

    if (m_currentNotation) {
        m_currentNotation->setIsOpen(true);

        const auto open = find(m_currentProject);
        if (open != m_openProjects.end()) {
            open->notation = m_currentNotation;
        }
    }
}

void GlobalContext::setCurrentPlayer(const muse::audio::IPlayerPtr& player)
{
    m_playbackState->setPlayer(player);
}

IPlaybackStatePtr GlobalContext::playbackState() const
{
    return m_playbackState;
}
