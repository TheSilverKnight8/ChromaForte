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
import QtQuick

import Muse.Ui
import Muse.UiComponents
import MuseScore.NotationScene

//! Chromaforte: the piano roll, only for looking at (SPEC 6)
Item {
    id: root

    property alias navigationSection: navPanel.section
    property alias contentNavigationPanelOrderStart: navPanel.order

    NavigationPanel {
        id: navPanel
        name: "PianoRollSection"
        direction: NavigationPanel.Vertical
        enabled: root.enabled && root.visible
    }

    StyledViewScrollAndZoomArea {
        anchors.fill: parent

        horizontalScrollbarSize: view.horizontalScrollbarSize
        startHorizontalScrollPosition: view.startHorizontalScrollPosition

        verticalScrollbarSize: view.verticalScrollbarSize
        startVerticalScrollPosition: view.startVerticalScrollPosition

        PianoRollView {
            id: view
            anchors.fill: parent
            clip: true

            Component.onCompleted: {
                view.load()
            }
        }

        onPinchToZoom: function(scale, pos) {
            view.pinchToZoom(scale, pos)
        }

        onScrollHorizontal: function(newPos) {
            view.scrollHorizontal(newPos)
        }

        onScrollVertical: function(newPos) {
            view.scrollVertical(newPos)
        }
    }
}
