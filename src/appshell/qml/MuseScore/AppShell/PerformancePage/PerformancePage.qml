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


pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Muse.Ui
import Muse.UiComponents
import Muse.Dock
import MuseScore.AppShell

import MuseScore.NotationScene
import MuseScore.Playback

DockPage {
    id: root

    objectName: "Performance"
    uri: "musescore://performance"

    required property NavigationSection topToolbarKeyNavSec

    property NotationPageModel pageModel: NotationPageModel {}

    mainToolBars: [
        DockToolBar {
            id: notationToolBar

            objectName: root.objectName + "_notationToolBar"
            title: qsTrc("appshell", "Notation toolbar")

            floatable: false
            closable: false
            resizable: false
            separatorsVisible: false

            alignment: DockToolBarAlignment.Center
            contentBottomPadding: 2

            navigationSection: root.topToolbarKeyNavSec

            NotationToolBar {
                navigationPanel.section: notationToolBar.navigationSection
                navigationPanel.order: 2
            }
        },

        DockToolBar {
            id: playbackToolBar

            objectName: root.objectName + "_playbackToolBar"
            title: qsTrc("appshell", "Playback controls")

            separatorsVisible: false
            alignment: DockToolBarAlignment.Right
            contentBottomPadding: 2

            navigationSection: root.topToolbarKeyNavSec

            PlaybackToolBar {
                navigationPanelSection: playbackToolBar.navigationSection
                navigationPanelOrder: 3

                floating: playbackToolBar.floating
            }
        },

        DockToolBar {
            id: undoRedoToolBar

            objectName: root.objectName + "_undoRedoToolBar"
            title: qsTrc("appshell", "Undo/redo toolbar")

            floatable: false
            closable: false
            resizable: false
            separatorsVisible: false

            alignment: DockToolBarAlignment.Right
            contentBottomPadding: 2

            navigationSection: root.topToolbarKeyNavSec

            UndoRedoToolBar {
                navigationPanel.section: undoRedoToolBar.navigationSection
                navigationPanel.order: 4
            }
        }
    ]

    panels: [
        DockPanel {
            id: pianoRollPanel

            objectName: root.pageModel.pianoRollPanelName()
            title: qsTrc("appshell", "Piano roll")

            height: 260
            minimumHeight: 160
            maximumHeight: 520

            minimumWidth: 10
            maximumWidth: 7500 //! NOTE: as in the Score tab

            groupName: "HORIZONTAL_PANELS"

            //! NOTE: hidden by default
            visible: false

            location: Location.Bottom

            dropDestinations: [ root.panelTopDropDestination, root.panelBottomDropDestination ]

            navigationSection: NavigationSection {
                name: "PerformanceBottomPanel"
                enabled: root.visible
                order: 7
            }

            PianoRollPanel {
                navigationSection: pianoRollPanel.navigationSection
                contentNavigationPanelOrderStart: pianoRollPanel.contentNavigationPanelOrderStart
            }
        }
    ]

    central: SplitView {
        id: splitView

        property alias navigationSection: notationView.navigationSection

        orientation: Qt.Vertical

        NotationView {
            id: notationView

            SplitView.fillWidth: true
            SplitView.preferredHeight: splitView.height * 0.36
            SplitView.minimumHeight: 80

            name: "PerformanceNotationView"
            performanceMode: true
        }

        PerformancePanel {
            SplitView.fillWidth: true
            SplitView.fillHeight: true
            SplitView.minimumHeight: 260

            navigationSection: notationView.navigationSection
            navigationOrder: notationView.navigationOrderEnd + 1
        }

        handle: Rectangle {
            implicitHeight: 4
            color: ui.theme.strokeColor
        }
    }

    statusBar: DockStatusBar {
        objectName: "performanceStatusBar"

        navigationSection: content.navigationSection

        NotationStatusBar {
            id: content
        }
    }
}
