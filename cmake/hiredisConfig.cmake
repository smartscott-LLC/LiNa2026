# Stub hiredisConfig.cmake — apt libhiredis-dev has no cmake config.
# redis-plus-plus calls find_dependency(hiredis); this satisfies it.
# The actual .so path is already baked into redis++-targets.cmake.

include(FindPkgConfig)
pkg_check_modules(HIREDIS_PKG QUIET hiredis)

if(NOT TARGET hiredis::hiredis)
    add_library(hiredis::hiredis SHARED IMPORTED)
    set_target_properties(hiredis::hiredis PROPERTIES
        IMPORTED_LOCATION "${HIREDIS_PKG_LINK_LIBRARIES}"
        INTERFACE_INCLUDE_DIRECTORIES "${HIREDIS_PKG_INCLUDE_DIRS}"
    )
    # Fallback: direct path if pkg-config link libs is empty
    if(NOT HIREDIS_PKG_LINK_LIBRARIES)
        find_library(HIREDIS_LIBRARY hiredis PATHS /usr/lib/x86_64-linux-gnu)
        set_target_properties(hiredis::hiredis PROPERTIES
            IMPORTED_LOCATION "${HIREDIS_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include/hiredis"
        )
    endif()
endif()

set(hiredis_FOUND TRUE)
