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

#include <memory>
#include <unordered_set>

#include <QElapsedTimer>
#include <qqmlintegration.h>

#include "uicomponents/qml/Muse/UiComponents/quickpaintedview.h"

#include "async/asyncable.h"
#include "modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "playback/iplaybackcontroller.h"
#include "ui/iuiconfiguration.h"

#include "pianorollnotes.h"

namespace mu::engraving {
class MasterScore;
}

namespace mu::notation {
//! Chromaforte: the piano roll (SPEC 6). The notes fall onto the keys of a piano, which light up while they are played.
//! It shows what is heard in the open tab, and it only shows: nothing can be changed in it.
class PianoRollView : public muse::uicomponents::QuickPaintedView, public muse::Contextable, public muse::async::Asyncable
{
    Q_OBJECT
    QML_ELEMENT;

    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(qreal startScrollPosition READ startScrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollbarSize READ scrollbarSize NOTIFY scrollChanged)

    muse::GlobalInject<muse::ui::IUiConfiguration> uiConfiguration;
    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };

public:
    explicit PianoRollView(QQuickItem* parent = nullptr);

    Q_INVOKABLE void load();
    Q_INVOKABLE void advance(); // for every frame while the piece is playing
    Q_INVOKABLE void scroll(qreal position);
    Q_INVOKABLE void zoom(qreal factor);

    bool isPlaying() const { return m_isPlaying; }
    qreal startScrollPosition() const;
    qreal scrollbarSize() const;

    void paint(QPainter* painter) override;

signals:
    void isPlayingChanged();
    void scrollChanged();

private:
    struct Key {
        double left = 0.0;
        double width = 0.0;
        bool isBlack = false;
    };

    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void wheelEvent(QWheelEvent* event) override;

    engraving::MasterScore* score() const;

    void onNotationChanged();
    void onPlaybackPositionChanged(double time);
    void updateIsPlaying();
    void scheduleRefresh();
    void refresh();
    void updateSelection();
    void showSelection();

    void setTime(double time);
    double endTime() const;
    double notesHeight() const;
    double visibleTime() const;
    double yOf(double time) const;
    void updateKeys();
    const Key* key(int pitch) const;

    QColor handColor(bool isLowerStaff) const;
    void paintLines(QPainter* painter) const;
    void paintNotes(QPainter* painter) const;
    void paintKeys(QPainter* painter) const;

    bool m_isLoaded = false;
    bool m_isRefreshScheduled = false;
    std::weak_ptr<INotation> m_notation; // the open score or part, while the piano roll is open

    PianoRollNotes m_notes;
    std::vector<PianoRollLine> m_lines;
    std::unordered_set<const void*> m_selected;

    std::vector<Key> m_keys;
    int m_lowestPitch = 0;

    double m_time = 0.0; // seconds; what is played then is at the keys
    double m_scale = 90.0; // pixels in a second

    bool m_isPlaying = false;
    double m_playbackTime = 0.0; // the last one the audio engine sent
    QElapsedTimer m_sincePlaybackTime;
    QElapsedTimer m_sinceFrame;
};
}
