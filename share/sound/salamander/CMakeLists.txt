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

# The default piano (SPEC.md, section 4): fetches the recordings, converts them to 16 bits and installs them.
# They are too large for this repository. Which version is used is fixed by the commit below.

set(SALAMANDER_URL "https://github.com/sfzinstruments/SalamanderGrandPiano.git")
set(SALAMANDER_COMMIT "3382bf9496bba2486f5ab0de55a264d1dfc38404")

set(SALAMANDER_SOURCE_DIR "" CACHE PATH "An existing checkout of the Salamander repository, to use instead of fetching it")

set(SALAMANDER_DIR "${CMAKE_CURRENT_BINARY_DIR}/Salamander Grand")
set(SALAMANDER_STAMP "${CMAKE_CURRENT_BINARY_DIR}/salamander.stamp")

add_executable(salamander_converter salamanderconverter.cpp)

# The same library as in the app, see SetupFlac.cmake
if (MUE_COMPILE_USE_SYSTEM_FLAC)
    find_package(FLAC)
    if (FLAC_FOUND)
        target_link_libraries(salamander_converter PRIVATE FLAC::FLAC)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(flac REQUIRED IMPORTED_TARGET flac)
        target_link_libraries(salamander_converter PRIVATE PkgConfig::flac)
    endif()
else()
    target_link_libraries(salamander_converter PRIVATE flac)
endif()

set_target_properties(salamander_converter PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF UNITY_BUILD OFF)
if (UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(salamander_converter PRIVATE Threads::Threads)
endif()

add_custom_command(
    OUTPUT "${SALAMANDER_STAMP}"
    COMMAND ${CMAKE_COMMAND}
        "-DURL=${SALAMANDER_URL}"
        "-DCOMMIT=${SALAMANDER_COMMIT}"
        "-DSOURCE_DIR=${SALAMANDER_SOURCE_DIR}"
        "-DFETCH_DIR=${CMAKE_CURRENT_BINARY_DIR}/fetched"
        "-DCONVERTER=$<TARGET_FILE:salamander_converter>"
        "-DTARGET_DIR=${SALAMANDER_DIR}"
        "-DSTAMP=${SALAMANDER_STAMP}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/MakeSalamander.cmake"
    DEPENDS salamander_converter "${CMAKE_CURRENT_SOURCE_DIR}/MakeSalamander.cmake"
    COMMENT "Fetching and converting the recordings of Salamander Grand (about 700 MB)"
    USES_TERMINAL
    VERBATIM
)

add_custom_target(salamander ALL DEPENDS "${SALAMANDER_STAMP}")

set(SALAMANDER_DESTINATION "${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}sound/Salamander Grand")
install(FILES "Salamander Grand.sfz" "Salamander Grand_License.md" DESTINATION "${SALAMANDER_DESTINATION}")
install(DIRECTORY "${SALAMANDER_DIR}/" DESTINATION "${SALAMANDER_DESTINATION}")
