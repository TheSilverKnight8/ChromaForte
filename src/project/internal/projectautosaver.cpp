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
#include "projectautosaver.h"

#include <algorithm>

#include <QRegularExpression>

#include "engraving/infrastructure/mscio.h"

#include "containers.h"
#include "defer.h"
#include "log.h"

using namespace muse;
using namespace mu::project;

void ProjectAutoSaver::init()
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::VeryCoarseTimer);
    m_timer.setInterval(configuration()->autoSaveIntervalMinutes() * 60000);

    QObject::connect(&m_timer, &QTimer::timeout, [this]() { onTrySave(); });

    if (configuration()->isAutoSaveEnabled()) {
        m_timer.start();
    }

    configuration()->autoSaveEnabledChanged().onReceive(this, [this](bool enabled) {
        if (enabled != m_timer.isActive()) {
            if (enabled) {
                m_timer.start();
            } else {
                m_timer.stop();
            }
        }
    });

    configuration()->autoSaveIntervalChanged().onReceive(this, [this](int minutes) {
        m_timer.setInterval(minutes * 60000);
    });

    onOpenProjectsChanged();

    globalContext()->openProjectsChanged().onNotify(this, [this]() {
        onOpenProjectsChanged();
    });
}

void ProjectAutoSaver::onOpenProjectsChanged()
{
    std::set<const INotationProject*> projects;

    for (const INotationProjectPtr& project : globalContext()->openProjects()) {
        projects.insert(project.get());
        if (muse::contains(m_projects, static_cast<const INotationProject*>(project.get()))) {
            continue;
        }

        if (project->isNewlyCreated() && !project->isImported()) {
            Ret ret = project->save(projectPath(project), SaveMode::AutoSave);
            if (!ret) {
                LOGE() << "[autosave] failed to save project, err: " << ret.toString();
            }
        }

        project->pathChanged().onNotify(this, [this]() {
            update();
        });

        project->needSave().notification.onNotify(this, [this]() {
            update();
        });
    }

    m_projects = std::move(projects);
    muse::remove_if(m_newProjectPaths, [this](const auto& pair) {
        return !muse::contains(m_projects, pair.first);
    });

    update();
}

bool ProjectAutoSaver::projectHasUnsavedChanges(const muse::io::path_t& projectPath) const
{
    muse::io::path_t autoSavePath = projectAutoSavePath(projectPath);
    return fileSystem()->exists(autoSavePath);
}

void ProjectAutoSaver::removeProjectUnsavedChanges(const muse::io::path_t& projectPath)
{
    muse::io::path_t path = projectPath;
    if (!isAutosaveOfNewlyCreatedProject(projectPath)) {
        path = projectAutoSavePath(projectPath);
    }

    fileSystem()->remove(path);
}

bool ProjectAutoSaver::isAutosaveOfNewlyCreatedProject(const muse::io::path_t& projectPath) const
{
    static const QRegularExpression NUMBER("^(_[0-9]+)?$");

    const muse::io::path_t first = configuration()->newProjectTemporaryPath();
    const QString name = io::completeBasename(projectPath).toQString();
    const QString firstName = io::completeBasename(first).toQString();

    return io::dirpath(projectPath) == io::dirpath(first)
           && io::suffix(projectPath) == io::suffix(first)
           && name.startsWith(firstName)
           && NUMBER.match(name.mid(firstName.size())).hasMatch();
}

muse::io::path_t ProjectAutoSaver::projectOriginalPath(const muse::io::path_t& projectAutoSavePath) const
{
    IF_ASSERT_FAILED(io::suffix(projectAutoSavePath) == AUTOSAVE_SUFFIX) {
        return engraving::mainFilePath(projectAutoSavePath);
    }

    muse::io::path_t withoutAutosaveSuffix = io::filename(projectAutoSavePath, false);

    return engraving::mainFilePath(io::absoluteDirpath(projectAutoSavePath).appendingComponent(withoutAutosaveSuffix));
}

muse::io::path_t ProjectAutoSaver::projectAutoSavePath(const muse::io::path_t& projectPath) const
{
    return engraving::containerPath(projectPath).appendingSuffix(AUTOSAVE_SUFFIX);
}

//! The changes of a score that has no unsaved ones any more, or that was closed, are not kept
void ProjectAutoSaver::update()
{
    TRACEFUNC;

    std::set<muse::io::path_t> unsaved;
    for (const INotationProjectPtr& project : globalContext()->openProjects()) {
        if (!project->isNewlyCreated()) {
            m_newProjectPaths.erase(project.get());
        }

        const bool isNew = project->isNewlyCreated() && !project->isImported();
        if (project->needSave().val || isNew) {
            unsaved.insert(projectPath(project));
        }
    }

    for (const muse::io::path_t& path : m_unsavedProjectPaths) {
        if (!muse::contains(unsaved, path)) {
            removeProjectUnsavedChanges(path);
        }
    }

    m_unsavedProjectPaths = std::move(unsaved);
}

void ProjectAutoSaver::onTrySave()
{
    TRACEFUNC;

    DEFER {
        if (configuration()->isAutoSaveEnabled()) {
            m_timer.start();
        }
    };

    for (const INotationProjectPtr& project : globalContext()->openProjects()) {
        trySave(project);
    }
}

void ProjectAutoSaver::trySave(const INotationProjectPtr& project)
{
    if (!project->needAutoSave()) {
        LOGD() << "[autosave] project does not need save";
        return;
    }

    if (!project->canSave()) {
        LOGD() << "[autosave] project could not be saved";
        return;
    }

    muse::io::path_t projectPath = this->projectPath(project);
    muse::io::path_t savePath = project->isNewlyCreated() ? projectPath : projectAutoSavePath(projectPath);

    Ret ret = project->save(savePath, SaveMode::AutoSave);
    if (!ret) {
        LOGE() << "[autosave] failed to save project, err: " << ret.toString();
        return;
    }

    project->setNeedAutoSave(false);

    LOGD() << "[autosave] successfully saved project";
}

muse::io::path_t ProjectAutoSaver::projectPath(const INotationProjectPtr& project) const
{
    if (!project->isNewlyCreated()) {
        return project->path();
    }

    const auto it = m_newProjectPaths.find(project.get());
    if (it != m_newProjectPaths.end()) {
        return it->second;
    }

    const auto isTaken = [this](const muse::io::path_t& path) {
        return fileSystem()->exists(path)
               || std::any_of(m_newProjectPaths.begin(), m_newProjectPaths.end(), [&path](const auto& pair) {
            return pair.second == path;
        });
    };

    const muse::io::path_t first = configuration()->newProjectTemporaryPath();
    muse::io::path_t path = first;
    for (int number = 2; isTaken(path); ++number) {
        path = io::dirpath(first) + "/" + io::completeBasename(first) + "_" + std::to_string(number) + "." + io::suffix(first);
    }

    m_newProjectPaths[project.get()] = path;
    return path;
}

//! A new score that is restored stays where it is
void ProjectAutoSaver::setNewProjectPath(const INotationProjectPtr& project, const muse::io::path_t& path)
{
    m_newProjectPaths[project.get()] = path;
}
