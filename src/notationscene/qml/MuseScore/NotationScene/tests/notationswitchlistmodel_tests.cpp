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

#include <QStringList>

#include "context/internal/globalcontext.h"
#include "notationscene/qml/MuseScore/NotationScene/notationswitchlistmodel.h"

#include "actions/tests/mocks/actionsdispatchermock.h"
#include "notation/tests/mocks/excerptnotationmock.h"
#include "notation/tests/mocks/masternotationmock.h"
#include "notation/tests/mocks/notationmock.h"
#include "project/tests/mocks/notationprojectmock.h"
#include "project/tests/mocks/projectfilescontrollermock.h"

using namespace ::testing;
using namespace mu::notation;
using namespace mu::project;
using namespace muse;

//! Chromaforte: the tabs of all scores that are open in the window
class NotationSwitchListModelTests : public ::testing::Test
{
protected:
    struct Sheet {
        std::shared_ptr<NiceMock<NotationMock> > notation = std::make_shared<NiceMock<NotationMock> >();
        std::shared_ptr<NiceMock<ExcerptNotationMock> > excerpt;
        QString name;
        bool isOpen = false;
        async::Notification openChanged;

        void setIsOpen(bool open)
        {
            if (isOpen != open) {
                isOpen = open;
                openChanged.notify();
            }
        }
    };
    using SheetPtr = std::shared_ptr<Sheet>;

    struct Score {
        std::shared_ptr<NiceMock<NotationProjectMock> > project = std::make_shared<NiceMock<NotationProjectMock> >();
        std::shared_ptr<NiceMock<MasterNotationMock> > master = std::make_shared<NiceMock<MasterNotationMock> >();
        SheetPtr main;
        std::vector<SheetPtr> parts;
        ExcerptNotationList excerpts;
        async::Notification excerptsChanged;
        ValNt<bool> needSave { false, {} };
    };
    using ScorePtr = std::shared_ptr<Score>;

    void SetUp() override
    {
        m_context = std::make_shared<mu::context::GlobalContext>();
        m_dispatcher = std::make_shared<NiceMock<actions::ActionsDispatcherMock> >();
        m_filesController = std::make_shared<NiceMock<ProjectFilesControllerMock> >();
        ON_CALL(*m_filesController, closeProject(_)).WillByDefault(Invoke([this](const INotationProjectPtr& project) {
            if (m_isClosingCanceled) {
                return false;
            }
            m_context->closeProject(project);
            return true;
        }));

        m_model = std::make_unique<NotationSwitchListModel>();
        m_model->context.set(m_context);
        m_model->dispatcher.set(m_dispatcher);
        m_model->projectFilesController.set(m_filesController);
        QObject::connect(m_model.get(), &NotationSwitchListModel::currentNotationIndexChanged, [this](int index) { m_current = index; });
        m_model->load();
    }

    SheetPtr makeSheet(const ScorePtr& score, const QString& name, bool isMaster)
    {
        SheetPtr result = std::make_shared<Sheet>();
        Sheet* sheet = result.get();
        sheet->name = name;
        const std::weak_ptr<IMasterNotation> master = score->master;
        ON_CALL(*sheet->notation, isMaster()).WillByDefault(Return(isMaster));
        ON_CALL(*sheet->notation, masterNotation()).WillByDefault(Invoke([master]() { return master.lock(); }));
        ON_CALL(*sheet->notation, name()).WillByDefault(Return(name));
        ON_CALL(*sheet->notation, isOpen()).WillByDefault(Invoke([sheet]() { return sheet->isOpen; }));
        ON_CALL(*sheet->notation, setIsOpen(_)).WillByDefault(Invoke([sheet](bool open) { sheet->setIsOpen(open); }));
        ON_CALL(*sheet->notation, openChanged()).WillByDefault(Return(sheet->openChanged));
        return result;
    }

    ScorePtr open(const QString& name, const QStringList& parts = {})
    {
        ScorePtr s = std::make_shared<Score>();
        m_scores.push_back(s);
        Score* score = s.get();
        score->main = makeSheet(s, name, true);
        for (const QString& partName : parts) {
            SheetPtr part = makeSheet(s, partName, false);
            part->excerpt = std::make_shared<NiceMock<ExcerptNotationMock> >();
            ON_CALL(*part->excerpt, notation()).WillByDefault(Return(part->notation));
            score->parts.push_back(part);
            score->excerpts.push_back(part->excerpt);
        }
        ON_CALL(*score->master, notation()).WillByDefault(Return(score->main->notation));
        ON_CALL(*score->master, excerpts()).WillByDefault(ReturnRef(score->excerpts));
        ON_CALL(*score->master, excerptsChanged()).WillByDefault(Return(score->excerptsChanged));
        ON_CALL(*score->master, setExcerptIsOpen(_, _)).WillByDefault(Invoke([](const INotationPtr notation, bool open) {
            notation->setIsOpen(open);
        }));
        ON_CALL(*score->project, masterNotation()).WillByDefault(Return(score->master));
        ON_CALL(*score->project, needSave()).WillByDefault(Invoke([score]() { return score->needSave; }));
        m_context->setCurrentProject(score->project);
        return s;
    }

    //! The tabs from left to right, the one that is shown in brackets, changed scores with a star
    QString tabs() const
    {
        const QHash<int, QByteArray> names = m_model->roleNames();
        QStringList result;
        for (int i = 0; i < m_model->rowCount(); ++i) {
            const QModelIndex index = m_model->index(i, 0);
            QString text = m_model->data(index, names.key("title")).toString();
            if (m_model->data(index, names.key("needSave")).toBool()) {
                text = "*" + text;
            }
            result << (i == m_current ? "[" + text + "]" : text);
        }
        return result.join(" ");
    }

    QStringList menu(int index) const
    {
        QStringList result;
        for (const QVariant& item : m_model->contextMenuItems(index)) {
            result << item.toMap()["id"].toString();
        }
        return result;
    }

    std::vector<ScorePtr> m_scores; // what the mocks use
    std::shared_ptr<mu::context::GlobalContext> m_context;
    std::shared_ptr<NiceMock<actions::ActionsDispatcherMock> > m_dispatcher;
    std::shared_ptr<NiceMock<ProjectFilesControllerMock> > m_filesController;
    std::unique_ptr<NotationSwitchListModel> m_model;
    int m_current = -1;
    bool m_isClosingCanceled = false;
};

TEST_F(NotationSwitchListModelTests, EachScoreHasATab)
{
    const ScorePtr a = open("A");
    EXPECT_EQ(tabs(), "[A]");
    const ScorePtr b = open("B");
    const ScorePtr c = open("C");
    EXPECT_EQ(tabs(), "A B [C]");

    m_model->setCurrentNotation(0);
    EXPECT_EQ(tabs(), "[A] B C");
    EXPECT_EQ(m_context->currentProject(), a->project);

    // Only the score with changes is marked, also in the background
    int changedRow = -1;
    QObject::connect(m_model.get(), &QAbstractItemModel::dataChanged, [&changedRow](const QModelIndex& index) { changedRow = index.row(); });
    b->needSave.set(true);
    EXPECT_EQ(changedRow, 1);
    EXPECT_EQ(tabs(), "[A] *B C");
}

TEST_F(NotationSwitchListModelTests, PartsAreNextToTheirScore)
{
    const ScorePtr a = open("A", { "a1", "a2" });
    open("B", { "b1" });
    m_model->setCurrentNotation(0);
    m_context->setCurrentNotation(a->parts[1]->notation);
    EXPECT_EQ(tabs(), "A [a2] B");
    m_context->setCurrentNotation(a->parts[0]->notation);
    EXPECT_EQ(tabs(), "A a2 [a1] B");

    // The part is there again after a visit to another score
    m_model->setCurrentNotation(3);
    EXPECT_EQ(tabs(), "A a2 a1 [B]");
    m_context->setCurrentProject(a->project);
    EXPECT_EQ(tabs(), "A a2 [a1] B");

    // Any tab of another score can be chosen
    m_model->setCurrentNotation(3);
    m_model->setCurrentNotation(1);
    EXPECT_EQ(tabs(), "A [a2] a1 B");

    m_model->closeNotation(1);
    EXPECT_EQ(tabs(), "[A] a1 B");

    // A part of a score in the background
    m_model->setCurrentNotation(2);
    m_model->closeNotation(1);
    EXPECT_EQ(tabs(), "A [B]");
}

TEST_F(NotationSwitchListModelTests, ClosingAScore)
{
    open("A");
    const ScorePtr b = open("B", { "b1" });
    m_context->setCurrentNotation(b->parts[0]->notation);
    const ScorePtr c = open("C");
    EXPECT_EQ(tabs(), "A B b1 [C]");

    // The one that is shown goes through File > Close
    EXPECT_CALL(*m_dispatcher, dispatch(Matcher<const actions::ActionCode&>(actions::ActionCode("file-close")))).Times(1);
    EXPECT_CALL(*m_filesController, closeProject(_)).Times(0);
    m_model->closeNotation(3);
    Mock::VerifyAndClearExpectations(m_dispatcher.get());
    Mock::VerifyAndClearExpectations(m_filesController.get());

    // One in the background goes with its parts
    m_model->closeNotation(1);
    EXPECT_EQ(tabs(), "A [C]");
}

TEST_F(NotationSwitchListModelTests, ClosingOtherTabs)
{
    open("A");
    const ScorePtr b = open("B", { "b1", "b2" });
    m_context->setCurrentNotation(b->parts[0]->notation);
    m_context->setCurrentNotation(b->parts[1]->notation);
    open("C");
    EXPECT_EQ(tabs(), "A B b1 b2 [C]");
    EXPECT_EQ(menu(0), QStringList({ "close-tab", "close-other-tabs", "close-all-tabs" }));

    // A part keeps its score
    m_model->closeOtherNotations(2);
    EXPECT_EQ(tabs(), "B [b1]");
    EXPECT_EQ(menu(0), QStringList({ "close-tab", "close-other-tabs", "close-all-tabs" }));
    EXPECT_EQ(menu(1), QStringList({ "close-tab", "close-all-tabs" }));

    m_model->closeOtherNotations(0);
    EXPECT_EQ(tabs(), "[B]");
    EXPECT_EQ(menu(0), QStringList({ "close-tab" }));

    // Cancel in the question about changes stops it
    open("C");
    open("D");
    m_isClosingCanceled = true;
    m_model->closeOtherNotations(0);
    EXPECT_EQ(tabs(), "[B] C D");

    EXPECT_CALL(*m_filesController, closeAllProjects(true)).Times(1);
    m_model->closeAllNotations();
}
