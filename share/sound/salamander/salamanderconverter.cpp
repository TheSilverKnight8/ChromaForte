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


//! Build tool: converts the .flac files of a folder to 16 bits, all else staying the same.
//! Usage: salamander_converter <folder> <new folder>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "FLAC/stream_decoder.h"
#include "FLAC/stream_encoder.h"

namespace fs = std::filesystem;

namespace {
constexpr unsigned TARGET_BITS = 16;

struct Conversion
{
    FLAC__StreamDecoder* decoder = FLAC__stream_decoder_new();
    FLAC__StreamEncoder* encoder = FLAC__stream_encoder_new();
    std::vector<FLAC__int32> samples;
    std::string target;
    bool isStarted = false;
    bool ok = true;

    ~Conversion()
    {
        FLAC__stream_decoder_delete(decoder);
        FLAC__stream_encoder_delete(encoder);
    }
};

FLAC__int32 roundToTarget(FLAC__int32 sample, unsigned bits)
{
    if (bits <= TARGET_BITS) {
        return sample;
    }

    const unsigned shift = bits - TARGET_BITS;
    const FLAC__int32 rounded = (sample + (1 << (shift - 1))) >> shift;
    const FLAC__int32 max = (1 << (TARGET_BITS - 1)) - 1;
    return rounded > max ? max : rounded;
}

FLAC__StreamDecoderWriteStatus onBlock(const FLAC__StreamDecoder*, const FLAC__Frame* frame, const FLAC__int32* const buffer[], void* data)
{
    Conversion& c = *static_cast<Conversion*>(data);
    const unsigned channels = frame->header.channels;
    const unsigned size = frame->header.blocksize;

    if (!c.isStarted) {
        c.isStarted = true;
        c.ok = FLAC__stream_encoder_set_channels(c.encoder, channels)
               && FLAC__stream_encoder_set_sample_rate(c.encoder, frame->header.sample_rate)
               && FLAC__stream_encoder_set_bits_per_sample(c.encoder, TARGET_BITS)
               && FLAC__stream_encoder_set_compression_level(c.encoder, 8)
               && FLAC__stream_encoder_set_verify(c.encoder, true)
               && FLAC__stream_encoder_init_file(c.encoder, c.target.c_str(), nullptr, nullptr) == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
    }

    if (c.ok) {
        c.samples.resize(static_cast<size_t>(channels) * size);
        for (unsigned i = 0; i < size; ++i) {
            for (unsigned channel = 0; channel < channels; ++channel) {
                c.samples[static_cast<size_t>(i) * channels + channel] = roundToTarget(buffer[channel][i], frame->header.bits_per_sample);
            }
        }

        c.ok = FLAC__stream_encoder_process_interleaved(c.encoder, c.samples.data(), size);
    }

    return c.ok ? FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE : FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
}

void onError(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void* data)
{
    static_cast<Conversion*>(data)->ok = false;
}

bool convert(const fs::path& source, const fs::path& target)
{
    Conversion c;
    c.target = target.string();

    FLAC__stream_decoder_set_md5_checking(c.decoder, true);

    c.ok = FLAC__stream_decoder_init_file(c.decoder, source.string().c_str(), onBlock, nullptr, onError, &c)
           == FLAC__STREAM_DECODER_INIT_STATUS_OK
           && FLAC__stream_decoder_process_until_end_of_stream(c.decoder)
           && c.ok;

    c.ok = FLAC__stream_decoder_finish(c.decoder) && c.ok; // false if the checksum is wrong
    c.ok = FLAC__stream_encoder_finish(c.encoder) && c.ok;

    return c.ok && c.isStarted;
}
}

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::cerr << "Usage: salamander_converter <folder> <new folder>\n";
        return 1;
    }

    const fs::path targetFolder = argv[2];

    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(argv[1])) {
        if (entry.path().extension() == ".flac") {
            files.push_back(entry.path());
        }
    }

    std::atomic<size_t> next = 0;
    std::atomic<bool> ok = true;

    auto work = [&]() {
        for (size_t i = next++; i < files.size() && ok; i = next++) {
            if (!convert(files[i], targetFolder / files[i].filename())) {
                std::cerr << "Cannot convert " + files[i].string() + "\n";
                ok = false;
            }
        }
    };

    std::vector<std::thread> threads(std::max(1u, std::thread::hardware_concurrency()));
    for (std::thread& thread : threads) {
        thread = std::thread(work);
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    return ok ? 0 : 1;
}
