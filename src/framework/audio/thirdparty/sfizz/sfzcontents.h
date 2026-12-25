/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Chromaforte, based on MuseScore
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

#include <set>
#include <string>

//! What an .sfz file is made of, read with the parser of sfizz.
//! This file is part of Chromaforte, not of sfizz. It keeps the parser's headers out of the rest of the app.
struct SfzContents
{
    //! Full path of the file itself
    std::string path;

    //! Number of regions that have a sound
    size_t regionCount = 0;

    //! Full paths of the files named by "#include"
    std::set<std::string> includedFiles;

    //! Full paths of the recordings. Those that are not there are listed in missingSamples instead, as written in the file.
    std::set<std::string> samples;
    std::set<std::string> missingSamples;
};

SfzContents readSfzContents(const std::string& path);
