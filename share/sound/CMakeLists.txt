# SPDX-License-Identifier: GPL-3.0-only
# MuseScore-Studio-CLA-applies
#
# MuseScore Studio
# Music Composition & Notation
#
# Copyright (C) 2021 MuseScore Limited and others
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

if (MUE_INSTALL_SOUNDFONT)

    if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/MS Basic.sf3")
      install (FILES FluidR3Mono_GM.sf3
          DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound
          RENAME "MS Basic.sf3"
          )
    else ()
      install(FILES
          "MS Basic.sf3"
          DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound
          )
    endif ()

    if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/MS Basic_License.md")
      install (FILES FluidR3Mono_License.md
          DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound
          RENAME "MS Basic_License.md")
    else ()
      install(FILES
          "MS Basic_License.md"
          DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound
          )
    endif ()

    # The licenses of the player for .sfz files ask for their text to come with the app
    set(sfizz_dir "${CMAKE_SOURCE_DIR}/src/framework/audio/thirdparty/sfizz/sfizz-1.2.3")
    file(GLOB_RECURSE sfizz_licenses RELATIVE "${sfizz_dir}" "${sfizz_dir}/LICENSE*" "${sfizz_dir}/license*" "${sfizz_dir}/COPYING*")
    list(REMOVE_DUPLICATES sfizz_licenses)
    list(SORT sfizz_licenses)
    set(sfizz_text "Chromaforte plays .sfz files with sfizz 1.2.3 (https://sfztools.github.io/sfizz/), which contains other libraries.\n")
    foreach (name ${sfizz_licenses})
        file(READ "${sfizz_dir}/${name}" text)
        string(APPEND sfizz_text "\n\n==== sfizz/${name} ====\n\n${text}")
    endforeach()
    file(CONFIGURE OUTPUT "sfizz_Licenses.txt" CONTENT "@sfizz_text@" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/sfizz_Licenses.txt" DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound)

    add_subdirectory(salamander)

endif (MUE_INSTALL_SOUNDFONT)

