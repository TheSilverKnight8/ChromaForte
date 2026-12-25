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
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

Item {
    id: root

    property alias navigationSection: navPanel.section
    property alias navigationOrder: navPanel.order

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42

            color: ui.theme.backgroundPrimaryColor

            NavigationPanel {
                id: controlsNavPanel
                name: "PerformanceValues"
                section: navPanel.section
                order: navPanel.order + 1
                direction: NavigationPanel.Horizontal
                accessible.name: qsTrc("performance", "Performance values")
            }

            StyledTextLabel {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12

                visible: !view.hasNotes && !view.hasTempoPoint
                horizontalAlignment: Text.AlignLeft
                opacity: 0.75
                text: qsTrc("performance", "Click in the tempo curve to add a point. Drag a note to play it earlier or later, or drag its end to change how long it sounds. Drag the dots below for loudness.")
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                visible: view.hasNotes || view.hasTempoPoint

                component ValueControl: IncrementalPropertyControl {
                    Layout.preferredWidth: 96
                    decimals: 1
                    navigation.panel: controlsNavPanel
                }

                StyledTextLabel {
                    visible: view.hasNotes
                    text: qsTrc("performance", "Later or earlier")
                }

                ValueControl {
                    objectName: "Start"
                    visible: view.hasNotes
                    currentValue: view.start
                    isIndeterminate: view.isStartMixed
                    decimals: 0
                    measureUnitsSymbol: qsTrc("global", "ms")
                    step: 5
                    minValue: -10000
                    maxValue: 10000
                    navigation.order: 1
                    navigation.accessible.name: qsTrc("performance", "Later or earlier") + " " + currentValue
                    onValueEditingFinished: function(newValue) { view.setStart(newValue) }
                }

                StyledTextLabel {
                    Layout.leftMargin: 12
                    visible: view.hasNotes
                    text: qsTrc("performance", "Length")
                }

                ValueControl {
                    objectName: "Length"
                    visible: view.hasNotes
                    currentValue: view.length
                    isIndeterminate: view.isLengthMixed
                    measureUnitsSymbol: "%"
                    step: 5
                    minValue: 5
                    maxValue: 800
                    navigation.order: 2
                    navigation.accessible.name: qsTrc("performance", "Length") + " " + currentValue
                    onValueEditingFinished: function(newValue) { view.setLength(newValue) }
                }

                StyledTextLabel {
                    Layout.leftMargin: 12
                    visible: view.hasNotes
                    text: qsTrc("performance", "Louder or softer")
                }

                ValueControl {
                    objectName: "Loudness"
                    visible: view.hasNotes
                    currentValue: view.loudness
                    isIndeterminate: view.isLoudnessMixed
                    decimals: 0
                    step: 1
                    minValue: -126
                    maxValue: 126
                    navigation.order: 3
                    navigation.accessible.name: qsTrc("performance", "Louder or softer") + " " + currentValue
                    onValueEditingFinished: function(newValue) { view.setLoudness(newValue) }
                }

                StyledTextLabel {
                    visible: view.hasTempoPoint
                    text: qsTrc("performance", "Tempo")
                }

                ValueControl {
                    objectName: "Tempo"
                    visible: view.hasTempoPoint
                    currentValue: view.tempo
                    measureUnitsSymbol: "%"
                    step: 1
                    minValue: 40
                    maxValue: 160
                    navigation.order: 4
                    navigation.accessible.name: qsTrc("performance", "Tempo") + " " + currentValue
                    onValueEditingFinished: function(newValue) { view.setTempo(newValue) }
                }

                FlatButton {
                    Layout.leftMargin: 12
                    enabled: view.isChanged
                    text: view.hasTempoPoint ? qsTrc("performance", "Remove point") : qsTrc("performance", "Set back to as written")
                    navigation.panel: controlsNavPanel
                    navigation.name: "AsWritten"
                    navigation.order: 5
                    onClicked: view.setAsWritten()
                }

                Item {
                    Layout.fillWidth: true
                }
            }
        }

        SeparatorLine { }

        StyledViewScrollAndZoomArea {
            Layout.fillWidth: true
            Layout.fillHeight: true

            horizontalScrollbarSize: view.horizontalScrollbarSize
            startHorizontalScrollPosition: view.startHorizontalScrollPosition

            verticalScrollbarSize: view.verticalScrollbarSize
            startVerticalScrollPosition: view.startVerticalScrollPosition

            PerformanceView {
                id: view
                anchors.fill: parent
                clip: true

                NavigationPanel {
                    id: navPanel
                    name: "PerformanceView" // known to UiContextResolver
                    enabled: view.enabled && view.visible
                    direction: NavigationPanel.Both
                    accessible.name: qsTrc("performance", "Performance")
                }

                NavigationControl {
                    id: viewNavCtrl
                    name: "Performance"
                    enabled: view.enabled && view.visible
                    panel: navPanel
                    order: 1

                    onActiveChanged: {
                        if (viewNavCtrl.active) {
                            view.forceActiveFocus()
                        }
                    }
                }

                NavigationFocusBorder {
                    navigationCtrl: viewNavCtrl
                    drawOutsideParent: false
                }

                onActiveFocusRequested: {
                    viewNavCtrl.requestActive()
                }

                Component.onCompleted: {
                    view.load()
                    Qt.callLater(viewNavCtrl.requestActive) // its keys work as soon as the tab is open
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
}
