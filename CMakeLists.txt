cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LIBVOX_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_vox.c
        ${CMAKE_CURRENT_SOURCE_DIR}/vox_adpcm.c
)

# No third-party archive: Dialogic ADPCM is a few dozen lines, written in
# vox_adpcm.c from Dialogic's application note.
SET(LIBVOX_LIBS)

SET(LIBVOX_INC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(libvox
        "${LIBVOX_SRC}"
        "${LIBVOX_LIBS}"
        []
        ""
        "${LIBVOX_INC}"
        ""
        "1")
