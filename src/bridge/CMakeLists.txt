# SPDX-License-Identifier: GPL-3.0-or-later
# The core is written in Rust. Cargo builds it and the C++ side of its interface.
find_program(CARGO cargo REQUIRED)
set(cargo_dir ${CMAKE_BINARY_DIR}/cargo)
set(core_library ${cargo_dir}/release/libkachel_core.a)
set(core_header ${cargo_dir}/cxxbridge/kachel-core/src/bridge.rs.h)
# Cargo knows best what has changed, so it is asked every time.
add_custom_target(kachel-core-build
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${cargo_dir} ${CARGO} build --quiet --release --locked
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/rust
    BYPRODUCTS ${core_library} ${core_header}
    COMMENT "Building the core with Cargo"
    VERBATIM
)

add_library(kachelbridge STATIC bridge.cpp bridge.h ${core_header})
add_dependencies(kachelbridge kachel-core-build)
target_include_directories(kachelbridge PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_include_directories(kachelbridge SYSTEM PUBLIC ${cargo_dir}/cxxbridge)
target_link_libraries(kachelbridge PUBLIC Qt6::Core ${core_library} ${CMAKE_DL_LIBS})
set_target_properties(kachelbridge PROPERTIES AUTOMOC OFF)
