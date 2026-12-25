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

#include "../editing/undo.h"

#include "performance.h"

namespace mu::engraving {
class EditPerformance : public UndoCommand
{
    OBJECT_ALLOCATOR(engraving, EditPerformance)

public:
    EditPerformance(Performance* performance, PerformanceEdit edit)
        : m_performance(performance), m_edit(std::move(edit)) {}

    UNDO_TYPE(CommandType::Unknown)
    UNDO_NAME("EditPerformance")
    UNDO_CHANGED_OBJECTS({})

private:
    void flip(EditData*) override { m_performance->apply(m_edit); }

    Performance* m_performance = nullptr;
    PerformanceEdit m_edit;
};
}
