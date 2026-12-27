# SPDX-License-Identifier: GPL-3.0-or-later
# The core is written in Rust. Cargo builds it and the C++ side of its interface.
find_program(CARGO cargo REQUIRED)
set(cargo_dir ${CMAKE_BINARY_DIR}/cargo)
set(core_library ${cargo_dir}/release/${CMAKE_STATIC_LIBRARY_PREFIX}kachel_core${CMAKE_STATIC_LIBRARY_SUFFIX})
set(core_header ${cargo_dir}/cxxbridge/kachel-core/src/bridge.rs.h)
# Cargo knows best what has changed, so it is asked every time.
add_custom_target(kachel-core-build
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${cargo_dir} ${CARGO} build --quiet --release --locked $<$<NOT:$<BOOL:${KACHEL_LINUX_DESKTOP}>>:--features=svg>
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/rust
    BYPRODUCTS ${core_library} ${core_header}
    COMMENT "Building the core with Cargo"
    VERBATIM
    COMMAND_EXPAND_LISTS
)

add_library(kachelbridge STATIC bridge.cpp bridge.h ${core_header})
add_dependencies(kachelbridge kachel-core-build)
target_include_directories(kachelbridge PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_include_directories(kachelbridge SYSTEM PUBLIC ${cargo_dir}/cxxbridge)
target_link_libraries(kachelbridge PUBLIC Qt6::Core ${core_library} ${CMAKE_DL_LIBS})
set_target_properties(kachelbridge PROPERTIES AUTOMOC OFF)
# What the core needs from the system
if(WIN32)
    target_link_libraries(kachelbridge PUBLIC advapi32 bcrypt cfgmgr32 hid iphlpapi kernel32 netapi32 ntdll ole32 oleaut32 pdh powrprof propsys psapi runtimeobject secur32 setupapi shell32 user32 userenv ws2_32)
elseif(APPLE)
    target_link_libraries(kachelbridge PUBLIC "-framework AppKit" "-framework CoreFoundation" "-framework IOKit" "-framework Security" iconv)
endif()
