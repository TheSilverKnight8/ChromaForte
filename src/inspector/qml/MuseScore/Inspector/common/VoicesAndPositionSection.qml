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
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import MuseScore.Inspector

import "../common"

Column {
    id: root

    width: parent.width

    required property InspectorModelWithVoiceAndPositionOptions model

    property NavigationPanel navigationPanel: null
    property int navigationRowStart: 1
    readonly property int navigationRowEnd: centerStavesSection.navigationRowEnd

    spacing: 12

    FlatRadioButtonGroupPropertyView {
        id: voiceAssignmentSection

        visible: root.model?.isMultiStaffInstrument ?? false

        titleText: qsTrc("inspector", "Applies to")
        propertyItem: root.model ? root.model.voiceAssignment : null

        navigationPanel: root.navigationPanel
        navigationRowStart: root.navigationRowStart

        model: [
            { text: qsTrc("inspector", "Both staves"), value: VoiceTypes.VOICE_ALL_IN_INSTRUMENT },
            { text: qsTrc("inspector", "This staff"), value: VoiceTypes.VOICE_ALL_IN_STAFF }
        ]
    }

    FlatRadioButtonGroupPropertyView {
        id: positionSection

        titleText: qsTrc("inspector", "Position")

        propertyItem: root.model ? root.model.voiceBasedPosition : null

        navigationPanel: root.navigationPanel
        navigationRowStart: voiceAssignmentSection.navigationRowEnd + 1

        model: [
            { text: qsTrc("inspector", "Auto"), value: DirectionTypes.VERTICAL_AUTO },
            { text: qsTrc("inspector", "Above"), value: DirectionTypes.VERTICAL_UP },
            { text: qsTrc("inspector", "Below"), value: DirectionTypes.VERTICAL_DOWN }
        ]
    }

    FlatRadioButtonGroupPropertyView {
        id: centerStavesSection

        visible: root.model && root.model.isMultiStaffInstrument
        enabled: root.model && root.model.isStaveCenteringAvailable

        titleText: qsTrc("inspector", "Center between staves")

        propertyItem: root.model ? root.model.centerBetweenStaves : null

        navigationPanel: root.navigationPanel
        navigationRowStart: positionSection.navigationRowEnd + 1

        model: [
            { text: qsTrc("inspector", "Auto"), value: DirectionTypes.CENTER_STAVES_AUTO },
            { text: qsTrc("inspector", "On"), value: DirectionTypes.CENTER_STAVES_ON },
            { text: qsTrc("inspector", "Off"), value: DirectionTypes.CENTER_STAVES_OFF }
        ]
    }
}
