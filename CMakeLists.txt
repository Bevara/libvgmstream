cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LIBVGMSTREAM_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_vgmstream.c
        ${CMAKE_CURRENT_SOURCE_DIR}/vgm_stubs.c
)

# libvgmstream.a as build_thirdparties.sh builds it: vgmstream with its
# built-in decoders only (no mpg123, Vorbis, FFmpeg, CELT or Speex).
SET(LIBVGMSTREAM_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libvgmstream.a
)

SET(LIBVGMSTREAM_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/include/vgmstream
)

add_filter(libvgmstream
        "${LIBVGMSTREAM_SRC}"
        "${LIBVGMSTREAM_LIBS}"
        []
        ""
        "${LIBVGMSTREAM_INC}"
        ""
        "1")
