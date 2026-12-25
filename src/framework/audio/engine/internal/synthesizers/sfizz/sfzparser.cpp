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


#include "sfzparser.h"

#include <sfzcontents.h>

using namespace muse;
using namespace muse::audio::synth;

RetVal<SoundFontMeta> SfzParser::parseSfz(const SoundFontPath& path)
{
    const SfzContents contents = readSfzContents(path.toStdString());

    if (contents.regionCount == 0) {
        return make_ret(Ret::Code::UnknownError, std::string("no sounds in the file"));
    }

    SoundFontMeta meta;
    meta.name = io::completeBasename(path).toStdString();
    meta.path = path;

    return RetVal<SoundFontMeta>::make_ok(meta);
}
