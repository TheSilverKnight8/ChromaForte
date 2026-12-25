# Plays pianos in the SFZ format (SPEC.md, section 4)

muse_create_thirdparty_module(sfizz)

include(${CMAKE_CURRENT_LIST_DIR}/sfizz.cmake)

target_sources(sfizz PRIVATE ${SFIZZ_SRC})

# Only sfizz's own headers are visible outside, as MuseScore has other versions of some of these libraries
target_include_directories(sfizz
    PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${SFIZZ_DIR}/src

    PRIVATE
    ${SFIZZ_DIR}/src/sfizz
    ${SFIZZ_DIR}/src/sfizz/utility/bit_array
    ${SFIZZ_DIR}/src/sfizz/utility/spin_mutex
    ${SFIZZ_DIR}/src/external/cpuid/src
    ${SFIZZ_DIR}/src/external/cpuid/platform/src
    ${SFIZZ_DIR}/src/external/hiir
    ${SFIZZ_DIR}/src/external/kiss_fft
    ${SFIZZ_DIR}/src/external/pugixml/src
    ${SFIZZ_DIR}/src/external/spline
    ${SFIZZ_DIR}/src/external/tunings/include
    ${SFIZZ_DIR}/external/abseil-cpp
    ${SFIZZ_DIR}/external/atomic_queue/include
    ${SFIZZ_DIR}/external/filesystem/include
    ${SFIZZ_DIR}/external/jsl/include
    ${SFIZZ_DIR}/external/simde
    ${SFIZZ_DIR}/external/st_audiofile/src
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/dr_libs
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/libaiff
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/stb_vorbis
    ${SFIZZ_DIR}/external/st_audiofile/thirdparty/wavpack/include
    ${SFIZZ_DIR}/external/threadpool
)

target_compile_definitions(sfizz PRIVATE
    GHC_FILESYSTEM_FWD
    NDEBUG # its own checks stop the program
    pugi=sfizz_pugi # MuseScore has another version of pugixml
    ENABLE_DSD
)

# MuseScore has another copy of stb_vorbis
foreach (name
    stb_vorbis_close
    stb_vorbis_decode_filename
    stb_vorbis_decode_frame_pushdata
    stb_vorbis_decode_memory
    stb_vorbis_flush_pushdata
    stb_vorbis_get_comment
    stb_vorbis_get_error
    stb_vorbis_get_file_offset
    stb_vorbis_get_frame_float
    stb_vorbis_get_frame_short
    stb_vorbis_get_frame_short_interleaved
    stb_vorbis_get_info
    stb_vorbis_get_sample_offset
    stb_vorbis_get_samples_float
    stb_vorbis_get_samples_float_interleaved
    stb_vorbis_get_samples_short
    stb_vorbis_get_samples_short_interleaved
    stb_vorbis_open_file
    stb_vorbis_open_file_section
    stb_vorbis_open_filename
    stb_vorbis_open_memory
    stb_vorbis_open_pushdata
    stb_vorbis_seek
    stb_vorbis_seek_frame
    stb_vorbis_seek_start
    stb_vorbis_stream_length_in_samples
    stb_vorbis_stream_length_in_seconds
)
    target_compile_definitions(sfizz PRIVATE ${name}=sfizz_${name})
endforeach()

if (NOT WIN32)
    target_compile_definitions(sfizz PRIVATE HAVE_FSEEKO)
endif()

set_target_properties(sfizz PROPERTIES
    CXX_STANDARD 14 # as in the build of sfizz itself
    UNITY_BUILD OFF
)

# The player is slow without optimization, also in debug builds
if (NOT MSVC)
    target_compile_options(sfizz PRIVATE -w -O3)
    # abseil-cpp relies on other headers for this one, which newer compilers do not include
    target_compile_options(sfizz PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cstdint>")

    set(SFIZZ_AVX_SRC
        ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantStringAVX.cpp
        ${SFIZZ_DIR}/src/sfizz/effects/impl/ResonantArrayAVX.cpp
        ${SFIZZ_DIR}/src/sfizz/simd/HelpersAVX.cpp
    )

    # These are chosen at run time on processors that have AVX
    if (APPLE)
        set_source_files_properties(${SFIZZ_AVX_SRC} PROPERTIES COMPILE_OPTIONS "-Xarch_x86_64;-mavx")
    elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
        set_source_files_properties(${SFIZZ_AVX_SRC} PROPERTIES COMPILE_OPTIONS "-mavx")
    endif()
endif()
