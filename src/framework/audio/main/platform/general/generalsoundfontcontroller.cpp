/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include "generalsoundfontcontroller.h"

#include "global/translation.h"
#include "global/io/path.h"

#include "audio/common/rpc/rpcpacker.h"

#include <sfzcontents.h>

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::rpc;
using namespace muse::audio::synth;

//! An .sfz file together with the files it needs
static io::paths_t sfzFiles(const io::path_t& path, const SfzContents& contents)
{
    io::paths_t result { path };
    result.insert(result.end(), contents.includedFiles.cbegin(), contents.includedFiles.cend());
    result.insert(result.end(), contents.samples.cbegin(), contents.samples.cend());
    return result;
}

//! The innermost folder that has all of them, with a slash at the end
static std::string commonFolder(const io::paths_t& files)
{
    std::string result = files.front().toStdString();

    for (const io::path_t& file : files) {
        const std::string path = file.toStdString();
        size_t length = 0;
        while (length < result.size() && length < path.size() && result[length] == path[length]) {
            ++length;
        }

        result.resize(length);
    }

    return result.substr(0, result.find_last_of('/') + 1);
}

GeneralSoundFontController::GeneralSoundFontController(const muse::modularity::ContextPtr& iocCtx)
    : muse::Contextable(iocCtx)
{
}

void GeneralSoundFontController::loadSoundFonts()
{
    configuration()->soundFontDirectoriesChanged().onReceive(this, [this](const io::paths_t&) {
        doLoadSoundFonts();
    });

    doLoadSoundFonts();
}

void GeneralSoundFontController::addSoundFont(const SoundFontUri& uri)
{
    io::path_t path = uri.toLocalFile();
    std::string title = muse::qtrc("audio", "Do you want to add SoundFont %1?")
                        .arg(io::filename(path).toQString()).toStdString();
    std::string body;

    if (isSfz(path)) {
        const SfzContents contents = readSfzContents(path.toStdString());
        const size_t missingCount = contents.missingSamples.size();

        if (contents.regionCount == 0 || (missingCount > 0 && contents.samples.empty())) {
            interactive()->error(muse::qtrc("audio", "%1 cannot be added").arg(io::filename(path).toQString()).toStdString(),
                                 contents.regionCount == 0
                                 ? muse::trc("audio", "There are no sounds in this file.")
                                 : muse::trc("audio", "Its recordings were not found. They are separate files, usually in a folder next to it."));
            return;
        }

        if (missingCount > 0) {
            body = muse::qtrc("audio", "%1 of its %2 recordings were not found, so some notes may be silent.")
                   .arg(missingCount).arg(missingCount + contents.samples.size()).toStdString();
        }
    }

    interactive()->question(title, body, {
        IInteractive::Button::No,
        IInteractive::Button::Yes
    })
    .onResolve(this, [this, path](const IInteractive::Result& res) {
        if (res.isButton(IInteractive::Button::No)) {
            LOGI() << "soundfont addition cancelled";
            return;
        }

        RetVal<io::path_t> newPath = resolveInstallationPath(path);
        if (!newPath.ret) {
            LOGE() << "failed resolve path, err: " << newPath.ret.toString();
            return;
        }

        if (fileSystem()->exists(newPath.val)) {
            std::string title = muse::trc("audio", "File already exists. Do you want to overwrite it?");

            std::string body = muse::qtrc("audio", "File path: %1")
                               .arg(newPath.val.toQString()).toStdString();

            interactive()->question(title, body, {
                IInteractive::Button::No,
                IInteractive::Button::Yes
            }, IInteractive::Button::Yes, IInteractive::WithIcon)
            .onResolve(this, [this, path, newPath](const IInteractive::Result& res) {
                if (res.isButton(IInteractive::Button::No)) {
                    LOGI() << "soundfont replacement cancelled";
                    return;
                }

                Ret ret = doAddSoundFont(path, newPath.val);
                if (ret) {
                    interactive()->info(muse::trc("audio", "SoundFont installed"),
                                        muse::trc("audio", "You can assign soundfonts to instruments using the mixer panel."),
                                        {}, 0, IInteractive::Option::WithIcon);
                } else {
                    LOGE() << "failed add soundfont, err: " << ret.toString();
                }
            });
        } else {
            Ret ret = doAddSoundFont(path, newPath.val);
            if (ret) {
                interactive()->info(muse::trc("audio", "SoundFont installed"),
                                    muse::trc("audio", "You can assign soundfonts to instruments using the mixer panel."),
                                    {}, 0, IInteractive::Option::WithIcon);
            } else {
                LOGE() << "failed add soundfont, err: " << ret.toString();
            }
        }
    });
}

Ret GeneralSoundFontController::doAddSoundFont(const io::path_t& src, const io::path_t& dst)
{
    Ret ret = isSfz(src) ? copySfz(src, dst) : fileSystem()->copy(src, dst, true /* replace */);

    if (ret) {
        synth::SoundFontUri uri = synth::SoundFontUri::fromLocalFile(dst);
        channel()->send(rpc::make_request(Method::AddSoundFont, RpcPacker::pack(uri)));
    }

    return ret;
}

Ret GeneralSoundFontController::copySfz(const io::path_t& src, const io::path_t& dst)
{
    const io::path_t srcPath = fileSystem()->absoluteFilePath(src);
    const io::paths_t files = sfzFiles(srcPath, readSfzContents(srcPath.toStdString()));
    const std::string srcFolder = commonFolder(files);

    // The files keep their places relative to each other
    const std::string sfzPlace = srcPath.toStdString().substr(srcFolder.size());
    const std::string dstFolder = dst.toStdString().substr(0, dst.size() - sfzPlace.size());

    if (srcFolder == dstFolder) {
        return make_ok(); // it is there already
    }

    for (const io::path_t& file : files) {
        const io::path_t dstFile = dstFolder + file.toStdString().substr(srcFolder.size());

        Ret ret = fileSystem()->makePath(io::dirpath(dstFile));
        if (ret) {
            ret = fileSystem()->copy(file, dstFile, true /* replace */);
        }

        if (!ret) {
            interactive()->error(muse::qtrc("audio", "%1 could not be copied").arg(io::filename(file).toQString()).toStdString(),
                                 ret.toString());
            return ret;
        }
    }

    return make_ok();
}

RetVal<io::path_t> GeneralSoundFontController::resolveInstallationPath(const io::path_t& path) const
{
    io::paths_t dirs = configuration()->userSoundFontDirectories();

    for (const io::path_t& dir : dirs) {
        if (fileSystem()->isWritable(dir)) {
            io::path_t newPath = dir + "/" + io::filename(path);

            if (isSfz(path)) { // it gets a folder of its own
                const io::path_t srcPath = fileSystem()->absoluteFilePath(path);
                const std::string srcFolder = commonFolder(sfzFiles(srcPath, readSfzContents(srcPath.toStdString())));
                newPath = dir + "/" + io::completeBasename(path) + "/" + srcPath.toStdString().substr(srcFolder.size());
            }

            return RetVal<io::path_t>::make_ok(newPath);
        }
    }

    return RetVal<io::path_t>(make_ret(Ret::Code::UnknownError));
}

void GeneralSoundFontController::doLoadSoundFonts()
{
    TRACEFUNC;

    static const std::vector<std::string> filters = { "*.sf2",  "*.sf3", "*.sfz" };
    io::paths_t dirs = configuration()->soundFontDirectories();

    std::vector<io::path_t> paths;
    for (const io::path_t& dir : dirs) {
        RetVal<io::paths_t> soundFonts = fileSystem()->scanFiles(dir, filters);
        if (!soundFonts.ret) {
            LOGE() << soundFonts.ret.toString();
            continue;
        }

        paths.insert(paths.end(), soundFonts.val.begin(), soundFonts.val.end());
    }

    // Many .sfz pianos are split into several files that include each other. Only the outermost ones are pianos.
    std::map<io::path_t, std::string> sfzPaths;
    std::set<std::string> included;
    for (const io::path_t& path : paths) {
        if (isSfz(path)) {
            SfzContents contents = readSfzContents(path.toStdString());
            sfzPaths.emplace(path, contents.path);
            included.merge(contents.includedFiles);
        }
    }

    muse::remove_if(paths, [&](const io::path_t& path) {
        return isSfz(path) && muse::contains(included, sfzPaths.at(path));
    });

    loadSoundFonts(paths);
}

void GeneralSoundFontController::loadSoundFonts(const std::vector<io::path_t>& paths)
{
    std::vector<synth::SoundFontUri> uris;
    uris.reserve(paths.size());
    for (const io::path_t& p : paths) {
        uris.push_back(synth::SoundFontUri::fromLocalFile(p));
    }
    channel()->send(rpc::make_request(Method::LoadSoundFonts, RpcPacker::pack(uris)));
}
