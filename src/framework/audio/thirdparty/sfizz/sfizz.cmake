# sfizz 1.2.3 (https://github.com/sfztools/sfizz, commit 4e70dc0bef53b41f2853ed46e26f5911114c92d0, BSD 2-Clause)
#
# Only the player itself and the parts of its libraries that it uses. The sources are unchanged,
# except for waitForBackgroundLoading() in FilePool.cpp, and four calls in atomic_queue.h that newer compilers reject.

set(SFIZZ_DIR ${CMAKE_CURRENT_LIST_DIR}/sfizz-1.2.3)

set(SFIZZ_SRC
    ${CMAKE_CURRENT_LIST_DIR}/filesystem.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sfzcontents.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sfzcontents.h


    # sfizz_internal
    ${SFIZZ_DIR}/src/sfizz/Synth.cpp
    ${SFIZZ_DIR}/src/sfizz/FileId.cpp
    ${SFIZZ_DIR}/src/sfizz/FilePool.cpp
    ${SFIZZ_DIR}/src/sfizz/FileMetadata.cpp
    ${SFIZZ_DIR}/src/sfizz/AudioReader.cpp
    ${SFIZZ_DIR}/src/sfizz/FilterPool.cpp
    ${SFIZZ_DIR}/src/sfizz/EQPool.cpp
    ${SFIZZ_DIR}/src/sfizz/RegionStateful.cpp
    ${SFIZZ_DIR}/src/sfizz/Region.cpp
    ${SFIZZ_DIR}/src/sfizz/Voice.cpp
    ${SFIZZ_DIR}/src/sfizz/ScopedFTZ.cpp
    ${SFIZZ_DIR}/src/sfizz/MidiState.cpp
    ${SFIZZ_DIR}/src/sfizz/Oversampler.cpp
    ${SFIZZ_DIR}/src/sfizz/ADSREnvelope.cpp
    ${SFIZZ_DIR}/src/sfizz/SfzFilter.cpp
    ${SFIZZ_DIR}/src/sfizz/Curve.cpp
    ${SFIZZ_DIR}/src/sfizz/Smoothers.cpp
    ${SFIZZ_DIR}/src/sfizz/Wavetables.cpp
    ${SFIZZ_DIR}/src/sfizz/Tuning.cpp
    ${SFIZZ_DIR}/src/sfizz/RegionSet.cpp
    ${SFIZZ_DIR}/src/sfizz/PolyphonyGroup.cpp
    ${SFIZZ_DIR}/src/sfizz/VoiceManager.cpp
    ${SFIZZ_DIR}/src/sfizz/VoiceStealing.cpp
    ${SFIZZ_DIR}/src/sfizz/RTSemaphore.cpp
    ${SFIZZ_DIR}/src/sfizz/Panning.cpp
    ${SFIZZ_DIR}/src/sfizz/Effects.cpp
    ${SFIZZ_DIR}/src/sfizz/LFO.cpp
    ${SFIZZ_DIR}/src/sfizz/LFODescription.cpp
    ${SFIZZ_DIR}/src/sfizz/PowerFollower.cpp
    ${SFIZZ_DIR}/src/sfizz/FlexEGDescription.cpp
    ${SFIZZ_DIR}/src/sfizz/FlexEnvelope.cpp
    ${SFIZZ_DIR}/src/sfizz/BeatClock.cpp
    ${SFIZZ_DIR}/src/sfizz/Metronome.cpp
    ${SFIZZ_DIR}/src/sfizz/SynthMessaging.cpp
    ${SFIZZ_DIR}/src/sfizz/WindowedSinc.cpp
    ${SFIZZ_DIR}/src/sfizz/Interpolators.cpp
    ${SFIZZ_DIR}/src/sfizz/Layer.cpp
    ${SFIZZ_DIR}/src/sfizz/Resources.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/ModId.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/ModKey.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/ModKeyHash.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/ModMatrix.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/ADSREnvelope.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/ChannelAftertouch.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/PolyAftertouch.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/Controller.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/FlexEnvelope.cpp
    ${SFIZZ_DIR}/src/sfizz/modulations/sources/LFO.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Nothing.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Filter.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Eq.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Apan.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Lofi.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Limiter.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Compressor.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Gate.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Disto.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Strings.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Fverb.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Rectify.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Gain.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/Width.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantString.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantStringSSE.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantStringAVX.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantArray.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantArraySSE.cpp
    ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantArrayAVX.cpp
    ${SFIZZ_DIR}/src/sfizz/utility/c++17/AlignedMemorySupport.cpp
    ${SFIZZ_DIR}/src/sfizz/SIMDHelpers.cpp
    ${SFIZZ_DIR}/src/sfizz/simd/HelpersNEON.cpp
    ${SFIZZ_DIR}/src/sfizz/simd/HelpersSSE.cpp
    ${SFIZZ_DIR}/src/sfizz/simd/HelpersAVX.cpp

    # sfizz_static
    ${SFIZZ_DIR}/src/sfizz/sfizz_wrapper.cpp
    ${SFIZZ_DIR}/src/sfizz/sfizz.cpp

    # sfizz_parser
    ${SFIZZ_DIR}/src/sfizz/Opcode.cpp
    ${SFIZZ_DIR}/src/sfizz/Defaults.cpp
    ${SFIZZ_DIR}/src/sfizz/OpcodeCleanup.cpp
    ${SFIZZ_DIR}/src/sfizz/parser/Parser.cpp
    ${SFIZZ_DIR}/src/sfizz/parser/ParserPrivate.cpp

    # sfizz_import
    ${SFIZZ_DIR}/src/sfizz/import/sfizz_import.cpp
    ${SFIZZ_DIR}/src/sfizz/import/ForeignInstrument.cpp
    ${SFIZZ_DIR}/src/sfizz/import/foreign_instruments/AudioFile.cpp
    ${SFIZZ_DIR}/src/sfizz/import/foreign_instruments/DecentSampler.cpp

    # sfizz_messaging
    ${SFIZZ_DIR}/src/sfizz/Messaging.cpp

    # sfizz_spin_mutex
    ${SFIZZ_DIR}/src/sfizz/utility/spin_mutex/spin_mutex.cpp
    ${SFIZZ_DIR}/src/sfizz/utility/spin_mutex/SpinMutex.cpp

    # sfizz_pugixml
    ${SFIZZ_DIR}/src/external/pugixml/src/pugixml.cpp

    # sfizz_spline
    ${SFIZZ_DIR}/src/external/spline/spline/spline.cpp

    # sfizz_tunings
    ${SFIZZ_DIR}/src/external/tunings/src/Tunings.cpp

    # sfizz_hiir_polyphase_iir2designer
    ${SFIZZ_DIR}/src/external/hiir/hiir/PolyphaseIir2Designer.cpp

    # sfizz_kissfft
    ${SFIZZ_DIR}/src/external/kiss_fft/kiss_fft.c
    ${SFIZZ_DIR}/src/external/kiss_fft/kiss_fftr.c

    # sfizz_cephes
    ${SFIZZ_DIR}/external/cephes/src/chbevl.c
    ${SFIZZ_DIR}/external/cephes/src/i0.c

    # sfizz_cpuid
    ${SFIZZ_DIR}/src/external/cpuid/src/cpuid/cpuinfo.cpp
    ${SFIZZ_DIR}/src/external/cpuid/src/cpuid/version.cpp


    # st_audiofile
    ${SFIZZ_DIR}/external/st_audiofile/src/st_audiofile.c
    ${SFIZZ_DIR}/external/st_audiofile/src/st_audiofile_common.c
    ${SFIZZ_DIR}/external/st_audiofile/src/st_audiofile_sndfile.c

    # st_audiofile_formats
    ${SFIZZ_DIR}/external/st_audiofile/src/st_audiofile_libs.c

    # aiff
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/libaiff/libaiff.all.c

    # wavpack
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/common_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/decorr_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/entropy_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/extra1.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/extra2.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/open_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/open_filename.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/open_legacy.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/open_raw.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/pack.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/pack_dns.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/pack_floats.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/pack_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/read_words.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/tags.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/tag_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/unpack.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/unpack_floats.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/unpack_seek.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/unpack_utils.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/write_words.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/pack_dsd.c
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/src/unpack_dsd.c

    # absl
    ${SFIZZ_DIR}/external/abseil-cpp/absl/base/internal/raw_logging.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/hash/internal/city.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/hash/internal/hash.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/hash/internal/low_level_hash.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/container/internal/raw_hash_set.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/ascii.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/charconv.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/internal/charconv_bigint.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/internal/charconv_parse.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/internal/memutil.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/match.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/numbers.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/str_cat.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/str_replace.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/strings/string_view.cc
    ${SFIZZ_DIR}/external/abseil-cpp/absl/base/internal/throw_delegate.cc
)
