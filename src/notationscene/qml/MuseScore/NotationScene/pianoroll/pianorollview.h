/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Chromaforte
 * A piano sheet music editor, based on MuseScore Studio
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

#include <unordered_set>

#include "rollview.h"

#include "async/asyncable.h"
#include "modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "playback/iplaybackcontroller.h"

#include "pianorollnotes.h"

namespace mu::notation {
//! Chromaforte: the piano roll below the sheet music (SPEC 6). It only shows the notes, nothing can be changed in it.
//! It shows what is written, each measure once, like the sheet music.
class PianoRollView : public RollView, public muse::async::Asyncable
{
    Q_OBJECT
    QML_ELEMENT;

    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };

public:
    explicit PianoRollView(QQuickItem* parent = nullptr);

    Q_INVOKABLE void load();

    void paint(QPainter* painter) override;

private:
    void itemChange(ItemChange change, const ItemChangeData& value) override;

    double totalTicks() const override;
    QRectF notesArea() const override;
    std::vector<Bar> bars() const override;

    engraving::Score* score() const;

    void onNotationChanged();
    void scheduleRefresh();
    void refresh();
    void updateSelection();
    void showSelection();

    bool m_isLoaded = false;
    bool m_isRefreshScheduled = false;
    std::weak_ptr<INotation> m_notation; // the open score or part, while the piano roll is open

    PianoRollNotes m_notes;
    std::unordered_set<size_t> m_selected;
    int m_playbackTick = 0;
};
}
