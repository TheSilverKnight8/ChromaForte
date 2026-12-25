# SPDX-License-Identifier: GPL-3.0-only
#
# Chromaforte, based on MuseScore
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 as
# published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#/

# Run while building, see CMakeLists.txt

function(run)
    execute_process(COMMAND ${ARGV} RESULT_VARIABLE result)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "Salamander Grand: this failed: ${ARGV}")
    endif()
endfunction()

if (NOT SOURCE_DIR)
    set(SOURCE_DIR "${FETCH_DIR}")
    find_program(GIT git REQUIRED)

    if (NOT EXISTS "${SOURCE_DIR}/.git")
        run("${GIT}" init --quiet "${SOURCE_DIR}")
    endif()

    # git checks that what it gets is this very commit
    run("${GIT}" -C "${SOURCE_DIR}" fetch --depth 1 "${URL}" "${COMMIT}")
    run("${GIT}" -c advice.detachedHead=false -C "${SOURCE_DIR}" checkout --quiet --force FETCH_HEAD)
endif()

file(REMOVE_RECURSE "${TARGET_DIR}")
file(MAKE_DIRECTORY "${TARGET_DIR}/Samples")
run("${CONVERTER}" "${SOURCE_DIR}/Samples" "${TARGET_DIR}/Samples")

file(GLOB data "${SOURCE_DIR}/Data/*.txt")
file(COPY ${data} DESTINATION "${TARGET_DIR}/Data")
file(REMOVE "${TARGET_DIR}/Data/tune_ret.txt") # another tuning, which is not used
file(COPY "${SOURCE_DIR}/LICENSE" DESTINATION "${TARGET_DIR}")

file(GLOB originals "${SOURCE_DIR}/Samples/*.flac")
file(GLOB converted "${TARGET_DIR}/Samples/*.flac")
list(LENGTH originals originals_count)
list(LENGTH converted converted_count)
if (originals_count EQUAL 0 OR NOT originals_count EQUAL converted_count)
    message(FATAL_ERROR "Salamander Grand: ${converted_count} of ${originals_count} recordings were converted")
endif()

# The originals are not needed any more
if (SOURCE_DIR STREQUAL FETCH_DIR)
    file(REMOVE_RECURSE "${FETCH_DIR}")
endif()

file(TOUCH "${STAMP}")
