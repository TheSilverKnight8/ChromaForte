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
#include <gtest/gtest.h>
#include <gmock/gmock.h>

#include <set>
#include <string>
#include <vector>

#include "context/internal/globalcontext.h"
#include "project/internal/projectautosaver.h"

#include "global/tests/mocks/filesystemmock.h"
#include "mocks/notationprojectmock.h"
#include "mocks/projectconfigurationmock.h"
#include "notation/tests/mocks/masternotationmock.h"
#include "notation/tests/mocks/notationmock.h"

using namespace ::testing;
using namespace mu::project;
using namespace mu::notation;
using namespace muse;

namespace mu::project {
//! Chromaforte: several scores are open in one window, each in a tab
class Project_OpenProjectsTests : public ::testing::Test
{
protected:
    struct Score {
        std::shared_ptr<NiceMock<NotationProjectMock> > project = std::make_shared<NiceMock<NotationProjectMock> >();
        std::shared_ptr<NiceMock<MasterNotationMock> > master = std::make_shared<NiceMock<MasterNotationMock> >();
        std::shared_ptr<NiceMock<NotationMock> > notation = std::make_shared<NiceMock<NotationMock> >();
        std::shared_ptr<NiceMock<NotationMock> > part = std::make_shared<NiceMock<NotationMock> >();
        std::string path;
        bool isNew = false;
        bool isPartOpen = true;
        ValNt<bool> needSave { false, {} };
        bool needAutoSave = false;
        async::Notification pathChanged;

        void change()
        {
            needSave.val = true;
            needAutoSave = true;
            needSave.notification.notify();
        }

        void saveAs(const std::string& newPath)
        {
            isNew = false;
            needAutoSave = false;
            if (needSave.val) {
                needSave.val = false;
                needSave.notification.notify();
            }
            if (path != newPath) {
                path = newPath;
                pathChanged.notify();
            }
        }
    };
    using ScorePtr = std::shared_ptr<Score>;

    void SetUp() override
    {
        m_configuration = std::make_shared<NiceMock<ProjectConfigurationMock> >();
        m_fileSystem = std::make_shared<NiceMock<io::FileSystemMock> >();
        m_globalContext = std::make_shared<mu::context::GlobalContext>();

        ON_CALL(*m_configuration, newProjectTemporaryPath()).WillByDefault(Return(io::path_t("/data/new_project.mscz")));
        ON_CALL(*m_fileSystem, exists(_)).WillByDefault(Invoke([this](const io::path_t& path) {
            return Ret(m_files.count(path.toStdString()) > 0);
        }));
        ON_CALL(*m_fileSystem, remove(_, _)).WillByDefault(Invoke([this](const io::path_t& path, bool) {
            m_files.erase(path.toStdString());
            return Ret(true);
        }));

        m_autoSaver = std::make_shared<ProjectAutoSaver>(nullptr);
        m_autoSaver->configuration.set(m_configuration);
        m_autoSaver->fileSystem.set(m_fileSystem);
        m_autoSaver->globalContext.set(m_globalContext);
        m_autoSaver->init();

        m_globalContext->openProjectsChanged().onNotify(nullptr, [this]() { m_listChanges++; });
        m_globalContext->currentProjectChanged().onNotify(nullptr, [this]() { m_currentChanges++; });
    }

    ScorePtr makeScore(const std::string& path, bool isNew = false)
    {
        ScorePtr s = std::make_shared<Score>();
        m_scores.push_back(s);
        Score* score = s.get();
        score->path = path;
        score->isNew = isNew;
        score->needSave.val = isNew;
        score->needAutoSave = isNew;
        ON_CALL(*s->master, notation()).WillByDefault(Return(s->notation));
        ON_CALL(*s->notation, isOpen()).WillByDefault(Return(true));
        ON_CALL(*s->part, isOpen()).WillByDefault(Invoke([score]() { return score->isPartOpen; }));
        ON_CALL(*s->project, masterNotation()).WillByDefault(Return(s->master));
        ON_CALL(*s->project, path()).WillByDefault(Invoke([score]() { return io::path_t(score->path); }));
        ON_CALL(*s->project, pathChanged()).WillByDefault(Return(s->pathChanged));
        ON_CALL(*s->project, isNewlyCreated()).WillByDefault(Invoke([score]() { return score->isNew; }));
        ON_CALL(*s->project, needSave()).WillByDefault(Invoke([score]() { return score->needSave; }));
        ON_CALL(*s->project, needAutoSave()).WillByDefault(Invoke([score]() { return score->needAutoSave; }));
        ON_CALL(*s->project, setNeedAutoSave(_)).WillByDefault(Invoke([score](bool need) { score->needAutoSave = need; }));
        ON_CALL(*s->project, canSave()).WillByDefault(Return(Ret(true)));
        ON_CALL(*s->project, save(_, SaveMode::AutoSave, _)).WillByDefault(Invoke([this](const io::path_t& to, SaveMode, bool) {
            m_files.insert(to.toStdString());
            return Ret(true);
        }));
        return s;
    }

    ScorePtr open(const std::string& path, bool isNew = false)
    {
        const ScorePtr score = makeScore(path, isNew);
        m_globalContext->setCurrentProject(score->project);
        return score;
    }

    void autosave()
    {
        m_autoSaver->onTrySave();
    }

    std::vector<std::string> paths() const
    {
        std::vector<std::string> result;
        for (const INotationProjectPtr& project : m_globalContext->openProjects()) {
            result.push_back(m_autoSaver->projectPath(project).toStdString());
        }
        return result;
    }

    std::vector<ScorePtr> m_scores; // what the mocks use
    std::shared_ptr<NiceMock<ProjectConfigurationMock> > m_configuration;
    std::shared_ptr<NiceMock<io::FileSystemMock> > m_fileSystem;
    std::shared_ptr<mu::context::GlobalContext> m_globalContext;
    std::shared_ptr<ProjectAutoSaver> m_autoSaver;
    std::set<std::string> m_files;
    int m_listChanges = 0;
    int m_currentChanges = 0;
};

TEST_F(Project_OpenProjectsTests, Opening_KeepsTheOthersOpen)
{
    const ScorePtr a = open("/a.mscz");
    const ScorePtr b = open("/b.mscz");
    EXPECT_EQ(paths(), std::vector<std::string>({ "/a.mscz", "/b.mscz" }));
    EXPECT_EQ(m_globalContext->currentProject(), b->project);
    EXPECT_EQ(m_globalContext->currentNotation(), b->notation);
    EXPECT_EQ(m_listChanges, 2);
    EXPECT_EQ(m_currentChanges, 2);

    // Switching changes nothing about what is open
    m_globalContext->setCurrentProject(a->project);
    EXPECT_EQ(paths(), std::vector<std::string>({ "/a.mscz", "/b.mscz" }));
    EXPECT_EQ(m_globalContext->currentProject(), a->project);
    EXPECT_EQ(m_globalContext->currentNotation(), a->notation);
    EXPECT_EQ(m_listChanges, 2);
    EXPECT_EQ(m_currentChanges, 3);
}

TEST_F(Project_OpenProjectsTests, Switching_ShowsThePartThatWasThere)
{
    const ScorePtr a = open("/a.mscz");
    m_globalContext->setCurrentNotation(a->part);
    const ScorePtr b = open("/b.mscz");
    EXPECT_EQ(m_globalContext->currentNotation(), b->notation);

    m_globalContext->setCurrentProject(a->project);
    EXPECT_EQ(m_globalContext->currentNotation(), a->part);

    // It was closed in the meantime
    m_globalContext->setCurrentProject(b->project);
    a->isPartOpen = false;
    m_globalContext->setCurrentProject(a->project);
    EXPECT_EQ(m_globalContext->currentNotation(), a->notation);
}

TEST_F(Project_OpenProjectsTests, Closing_ShowsTheNextOne)
{
    const ScorePtr a = open("/a.mscz");
    const ScorePtr b = open("/b.mscz");
    const ScorePtr c = open("/c.mscz");

    // One that isn't shown
    m_currentChanges = 0;
    m_globalContext->closeProject(a->project);
    EXPECT_EQ(paths(), std::vector<std::string>({ "/b.mscz", "/c.mscz" }));
    EXPECT_EQ(m_globalContext->currentProject(), c->project);
    EXPECT_EQ(m_currentChanges, 0);

    // The one to the right, or the last one
    const ScorePtr d = open("/d.mscz");
    m_globalContext->setCurrentProject(c->project);
    m_globalContext->closeProject(c->project);
    EXPECT_EQ(m_globalContext->currentProject(), d->project);
    EXPECT_EQ(m_globalContext->currentNotation(), d->notation);
    m_globalContext->closeProject(d->project);
    EXPECT_EQ(m_globalContext->currentProject(), b->project);

    m_globalContext->closeProject(d->project); // is closed already
    EXPECT_EQ(paths(), std::vector<std::string>({ "/b.mscz" }));

    m_globalContext->closeProject(b->project);
    EXPECT_TRUE(paths().empty());
    EXPECT_FALSE(m_globalContext->currentProject());
    EXPECT_FALSE(m_globalContext->currentNotation());
}

TEST_F(Project_OpenProjectsTests, NoCurrentProject_ClosesAll)
{
    open("/a.mscz");
    open("/b.mscz");
    m_globalContext->setCurrentProject(nullptr);
    EXPECT_TRUE(paths().empty());
    EXPECT_FALSE(m_globalContext->currentNotation());
    EXPECT_EQ(m_listChanges, 3);
}

TEST_F(Project_OpenProjectsTests, Autosave_SavesAllWithChanges)
{
    const ScorePtr a = open("/a.mscz");
    const ScorePtr b = open("/b.mscz");
    const ScorePtr c = open("/c.mscz");
    a->change();
    c->change();
    autosave();
    EXPECT_EQ(m_files, std::set<std::string>({ "/a.mscz.autosave", "/c.mscz.autosave" }));

    // They stay when another score is shown, opened or closed
    m_globalContext->setCurrentProject(b->project);
    open("/d.mscz");
    m_globalContext->closeProject(b->project);
    EXPECT_EQ(m_files, std::set<std::string>({ "/a.mscz.autosave", "/c.mscz.autosave" }));

    // Until the score is saved or closed
    a->saveAs("/a.mscz");
    EXPECT_EQ(m_files, std::set<std::string>({ "/c.mscz.autosave" }));
    m_globalContext->closeProject(c->project);
    EXPECT_TRUE(m_files.empty());
}

TEST_F(Project_OpenProjectsTests, NewScores_HaveAPlaceOfTheirOwn)
{
    const ScorePtr a = open("Untitled", true);
    const ScorePtr b = open("Untitled", true);
    const std::vector<std::string> expected { "/data/new_project.mscz", "/data/new_project_2.mscz" };
    EXPECT_EQ(paths(), expected);
    EXPECT_EQ(m_files, std::set<std::string>(expected.begin(), expected.end()));
    for (const std::string& path : expected) {
        EXPECT_TRUE(m_autoSaver->isAutosaveOfNewlyCreatedProject(path));
    }

    a->saveAs("/a.mscz");
    EXPECT_EQ(paths(), std::vector<std::string>({ "/a.mscz", "/data/new_project_2.mscz" }));
    EXPECT_EQ(m_files, std::set<std::string>({ "/data/new_project_2.mscz" }));

    open("Untitled", true);
    EXPECT_EQ(paths(), std::vector<std::string>({ "/a.mscz", "/data/new_project_2.mscz", "/data/new_project.mscz" }));

    m_globalContext->closeProject(b->project);
    EXPECT_EQ(m_files, std::set<std::string>({ "/data/new_project.mscz" }));
}

TEST_F(Project_OpenProjectsTests, NewScores_StayWhereTheyAreWhenRestored)
{
    m_files = { "/data/new_project_2.mscz" };
    const ScorePtr a = makeScore("Untitled", true);
    m_autoSaver->setNewProjectPath(a->project, "/data/new_project_2.mscz");
    m_globalContext->setCurrentProject(a->project);
    EXPECT_EQ(paths(), std::vector<std::string>({ "/data/new_project_2.mscz" }));
    EXPECT_EQ(m_files, std::set<std::string>({ "/data/new_project_2.mscz" }));

    for (const char* path : { "/a.mscz", "/data/a.mscz", "/data/new_project.mscx", "/new_project.mscz", "/data/new_project_b.mscz",
                              "/data/new_project_2b.mscz", "/data/new_projects.mscz", "/data/my_new_project.mscz" }) {
        EXPECT_FALSE(m_autoSaver->isAutosaveOfNewlyCreatedProject(path)) << path;
    }
}
}
