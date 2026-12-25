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

#include "sfzcontents.h"

#include <algorithm>
#include <map>

#include "parser/Parser.h"
#include "parser/ParserListener.h"

namespace {
std::string lowerCase(std::string str)
{
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) {
        return static_cast<char>(c < 128 ? std::tolower(c) : c);
    });
    return str;
}

//! Like the player, which also accepts a name whose upper and lower case differ from the file
bool findFile(const fs::path& path, fs::path& found)
{
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) {
        found = path;
        return true;
    }

    fs::path current = path.root_path();
    for (const fs::path& part : path.relative_path()) {
        fs::path next = current / part;

        if (part != "." && part != ".." && !fs::exists(next, ec)) {
            const std::string wanted = lowerCase(part.string());
            bool ok = false;

            for (fs::directory_iterator it(current, ec), end; !ec && it != end; it.increment(ec)) {
                if (lowerCase(it->path().filename().string()) == wanted) {
                    next = it->path();
                    ok = true;
                    break;
                }
            }

            if (!ok) {
                return false;
            }
        }

        current = next;
    }

    if (!fs::is_regular_file(current, ec)) {
        return false;
    }

    found = current;
    return true;
}

class ContentsReader : public sfz::ParserListener
{
public:
    SfzContents read(const std::string& path)
    {
        const fs::path sfzPath = fs::absolute(fs::path(path)).lexically_normal();
        m_directory = sfzPath.parent_path();
        m_contents.path = sfzPath.string();

        m_parser.setListener(this);
        m_parser.parseFile(sfzPath);

        for (const std::string& file : m_parser.getIncludedFiles()) {
            const fs::path normal = fs::path(file).lexically_normal();
            if (normal != sfzPath) {
                m_contents.includedFiles.insert(normal.string());
            }
        }

        return m_contents;
    }

private:
    void onParseFullBlock(const std::string& header, const std::vector<sfz::Opcode>& opcodes) override
    {
        if (header == "control") {
            m_defaultPath = value(opcodes, "default_path");
            std::replace(m_defaultPath.begin(), m_defaultPath.end(), '\\', '/');
            return;
        }

        static const std::vector<std::string> LEVELS { "global", "master", "group", "region" };
        const auto level = std::find(LEVELS.cbegin(), LEVELS.cend(), header);
        if (level == LEVELS.cend()) {
            return;
        }

        // A new block replaces those of its own level and of the levels below it
        for (auto it = level; it != LEVELS.cend(); ++it) {
            m_samples.erase(*it);
        }

        const std::string sample = value(opcodes, "sample");
        if (!sample.empty()) {
            m_samples[header] = sample;
        }

        if (header != "region") {
            return;
        }

        for (auto it = LEVELS.crbegin(); it != LEVELS.crend(); ++it) {
            const auto found = m_samples.find(*it);
            if (found != m_samples.cend()) {
                addSample(found->second);
                break;
            }
        }
    }

    void addSample(std::string sample)
    {
        ++m_contents.regionCount;

        if (sample.front() == '*') { // made by the player itself, such as "*sine"
            return;
        }

        std::replace(sample.begin(), sample.end(), '\\', '/');
        sample = m_defaultPath + sample;

        if (!m_seen.insert(sample).second) {
            return;
        }

        fs::path found;
        if (findFile((m_directory / fs::path(sample)).lexically_normal(), found)) {
            m_contents.samples.insert(found.string());
        } else {
            m_contents.missingSamples.insert(sample);
        }
    }

    static std::string value(const std::vector<sfz::Opcode>& opcodes, const std::string& name)
    {
        for (auto it = opcodes.crbegin(); it != opcodes.crend(); ++it) {
            if (it->name == name) {
                const size_t from = it->value.find_first_not_of(" \t\r\n");
                const size_t to = it->value.find_last_not_of(" \t\r\n");
                return from == std::string::npos ? std::string() : it->value.substr(from, to - from + 1);
            }
        }

        return std::string();
    }

    sfz::Parser m_parser;
    fs::path m_directory;
    std::string m_defaultPath;
    std::map<std::string, std::string> m_samples;
    std::set<std::string> m_seen;
    SfzContents m_contents;
};
}

SfzContents readSfzContents(const std::string& path)
{
    return ContentsReader().read(path);
}
