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

#include "notationswitchlistmodel.h"

#include "log.h"

using namespace mu::notation;
using namespace mu::project;

NotationSwitchListModel::NotationSwitchListModel(QObject* parent)
    : QAbstractListModel(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    m_notationChangedReceiver = std::make_unique<muse::async::Asyncable>();
}

void NotationSwitchListModel::load()
{
    TRACEFUNC;

    onOpenProjectsChanged();
    context()->openProjectsChanged().onNotify(m_notationChangedReceiver.get(), [this]() {
        onOpenProjectsChanged();
    });

    onCurrentNotationChanged();
    context()->currentNotationChanged().onNotify(m_notationChangedReceiver.get(), [this]() {
        onCurrentNotationChanged();
    });
}

void NotationSwitchListModel::onOpenProjectsChanged()
{
    async_disconnectAll();

    loadNotations();

    for (const INotationProjectPtr& project : context()->openProjects()) {
        project->masterNotation()->excerptsChanged().onNotify(this, [this]() {
            loadNotations();
        });

        listenProjectSavingStatusChanged(project);
    }
}

void NotationSwitchListModel::onCurrentNotationChanged()
{
    INotationPtr notation = context()->currentNotation();
    if (!notation) {
        return;
    }

    int currentNotationIndex = m_notations.indexOf(notation);
    if (currentNotationIndex != -1) {
        emit currentNotationIndexChanged(currentNotationIndex);
    }
}

void NotationSwitchListModel::loadNotations()
{
    TRACEFUNC;

    beginResetModel();
    m_notations.clear();

    for (const INotationProjectPtr& project : context()->openProjects()) {
        loadNotations(project->masterNotation());
    }

    endResetModel();

    const IMasterNotationPtr current = context()->currentMasterNotation();
    if (current && !m_notations.contains(context()->currentNotation())) {
        context()->setCurrentNotation(current->notation());
    }

    onCurrentNotationChanged();
}

//! The parts are next to their score
void NotationSwitchListModel::loadNotations(const IMasterNotationPtr& masterNotation)
{
    m_notations << masterNotation->notation();
    listenNotationOpeningStatus(masterNotation->notation());

    for (const IExcerptNotationPtr& excerpt: masterNotation->excerpts()) {
        if (excerpt->notation()->isOpen()) {
            m_notations << excerpt->notation();
        }

        listenNotationOpeningStatus(excerpt->notation());
        listenExcerptNotationTitleChanged(excerpt);
    }
}

void NotationSwitchListModel::listenNotationOpeningStatus(INotationPtr notation)
{
    INotationWeakPtr weakNotationPtr = notation;

    notation->openChanged().onNotify(this, [this, weakNotationPtr]() {
        INotationPtr notation = weakNotationPtr.lock();
        if (!notation) {
            return;
        }

        if (notation->isOpen()) {
            if (m_notations.contains(notation)) {
                return;
            }

            const int notationIndex = nextIndexOf(projectOf(notation));
            beginInsertRows(QModelIndex(), notationIndex, notationIndex);
            m_notations.insert(notationIndex, notation);
            endInsertRows();
            onCurrentNotationChanged();
        } else {
            int notationIndex = m_notations.indexOf(notation);
            if (notationIndex == -1) {
                return;
            }

            beginRemoveRows(QModelIndex(), notationIndex, notationIndex);
            m_notations.removeAt(notationIndex);
            endRemoveRows();
            onCurrentNotationChanged();
        }
    }, Asyncable::Mode::SetReplace);
}

void NotationSwitchListModel::listenExcerptNotationTitleChanged(IExcerptNotationPtr excerptNotation)
{
    INotationWeakPtr weakNotationPtr = excerptNotation->notation();

    excerptNotation->nameChanged().onNotify(this, [this, weakNotationPtr]() {
        INotationPtr notation = weakNotationPtr.lock();
        if (!notation) {
            return;
        }

        int index = m_notations.indexOf(notation);
        if (index == -1) {
            return;
        }

        QModelIndex modelIndex = this->index(index);
        emit dataChanged(modelIndex, modelIndex, { RoleTitle });
    }, Asyncable::Mode::SetReplace);
}

void NotationSwitchListModel::listenProjectSavingStatusChanged(const INotationProjectPtr& project)
{
    const INotationWeakPtr notation = project->masterNotation()->notation();

    project->needSave().notification.onNotify(this, [this, notation]() {
        updateMasterNotation(notation, { RoleNeedSave, RoleIsCloud });
    });

    project->displayNameChanged().onNotify(this, [this, notation]() {
        updateMasterNotation(notation, { RoleTitle, RoleIsCloud });
    });
}

void NotationSwitchListModel::updateMasterNotation(const INotationWeakPtr& notation, const QVector<int>& roles)
{
    const int index = m_notations.indexOf(notation.lock());
    if (index == -1) {
        return;
    }

    const QModelIndex modelIndex = this->index(index);
    emit dataChanged(modelIndex, modelIndex, roles);
}

INotationPtr NotationSwitchListModel::currentNotation() const
{
    return context()->currentNotation();
}

INotationProjectPtr NotationSwitchListModel::projectOf(const INotationPtr& notation) const
{
    for (const INotationProjectPtr& project : context()->openProjects()) {
        if (project->masterNotation() == notation->masterNotation()) {
            return project;
        }
    }

    return nullptr;
}

//! Where the next part of a score comes
int NotationSwitchListModel::nextIndexOf(const INotationProjectPtr& project) const
{
    int result = m_notations.size();
    while (result > 0 && projectOf(m_notations[result - 1]) != project) {
        --result;
    }

    return result > 0 ? result : m_notations.size();
}

QVariant NotationSwitchListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }

    INotationPtr notation = m_notations[index.row()];

    switch (role) {
    case RoleTitle: return QVariant::fromValue(notation->name());
    case RoleNeedSave: {
        const INotationProjectPtr project = projectOf(notation);
        const bool needSave = project && project->needSave().val && isMasterNotation(notation);
        return QVariant::fromValue(needSave);
    }
    case RoleIsCloud: {
        const INotationProjectPtr project = projectOf(notation);
        const bool isCloud = project && project->isCloudProject() && isMasterNotation(notation);
        return QVariant::fromValue(isCloud);
    }
    }

    return QVariant();
}

int NotationSwitchListModel::rowCount(const QModelIndex&) const
{
    return m_notations.size();
}

QHash<int, QByteArray> NotationSwitchListModel::roleNames() const
{
    static const QHash<int, QByteArray> roles {
        { RoleTitle, "title" },
        { RoleNeedSave, "needSave" },
        { RoleIsCloud, "isCloud" }
    };

    return roles;
}

void NotationSwitchListModel::setCurrentNotation(int index)
{
    if (!isIndexValid(index)) {
        return;
    }

    const INotationPtr notation = m_notations[index];
    if (const INotationProjectPtr project = projectOf(notation)) {
        context()->setCurrentProject(project);
        context()->setCurrentNotation(notation);
    }
}

void NotationSwitchListModel::closeNotation(int index)
{
    if (!isIndexValid(index)) {
        return;
    }

    INotationPtr notation = m_notations[index];
    const INotationProjectPtr project = projectOf(notation);
    if (!project) {
        return;
    }

    if (isMasterNotation(notation)) {
        if (project == context()->currentProject()) {
            dispatcher()->dispatch("file-close");
        } else {
            projectFilesController()->closeProject(project);
        }
    } else {
        if (notation == currentNotation()) {
            // Set new current notation
            context()->setCurrentNotation(m_notations[std::max(0, index - 1)]);
        }
        project->masterNotation()->setExcerptIsOpen(notation, false);
    }
}

void NotationSwitchListModel::closeOtherNotations(int index)
{
    if (!isIndexValid(index)) {
        return;
    }

    INotationPtr notationToKeepOpen = m_notations[index];
    const INotationProjectPtr projectToKeepOpen = projectOf(notationToKeepOpen);
    if (!projectToKeepOpen) {
        return;
    }

    setCurrentNotation(index);

    // Copy the list to avoid modifying it while iterating
    QList<INotationPtr> notations = m_notations;

    for (const INotationPtr& notation : notations) {
        if (!isMasterNotation(notation) && notation != notationToKeepOpen && projectOf(notation) == projectToKeepOpen) {
            projectToKeepOpen->masterNotation()->setExcerptIsOpen(notation, false);
        }
    }

    for (const INotationProjectPtr& project : context()->openProjects()) {
        if (project != projectToKeepOpen && !projectFilesController()->closeProject(project)) {
            return;
        }
    }
}

void NotationSwitchListModel::closeAllNotations()
{
    projectFilesController()->closeAllProjects();
}

QVariantList NotationSwitchListModel::contextMenuItems(int index) const
{
    if (!isIndexValid(index)) {
        return {};
    }

    QVariantList result {
        QVariantMap { { "id", "close-tab" }, { "title", muse::qtrc("notation", "Close tab") } },
    };

    // The score of a part stays open with it
    const int tabsToKeep = isMasterNotation(m_notations[index]) ? 1 : 2;
    bool canCloseOtherTabs = rowCount() > tabsToKeep;
    if (canCloseOtherTabs) {
        result << QVariantMap { { "id", "close-other-tabs" }, { "title", muse::qtrc("notation", "Close other tabs") } };
    }

    bool canCloseAllTabs = rowCount() > 1;
    if (canCloseAllTabs) {
        result << QVariantMap { { "id", "close-all-tabs" }, { "title", muse::qtrc("notation", "Close all tabs") } };
    }

    return result;
}

void NotationSwitchListModel::handleContextMenuItem(int index, const QString& itemId)
{
    if (itemId == "close-tab") {
        closeNotation(index);
    } else if (itemId == "close-other-tabs") {
        closeOtherNotations(index);
    } else if (itemId == "close-all-tabs") {
        closeAllNotations();
    }
}

bool NotationSwitchListModel::isIndexValid(int index) const
{
    return index >= 0 && index < m_notations.size();
}

bool NotationSwitchListModel::isMasterNotation(const INotationPtr notation) const
{
    return notation->isMaster();
}
