# SPDX-License-Identifier: GPL-3.0-or-later
# Experiments from docs/plan.md, step 1. Not part of the app.
add_executable(spike_hid hid/main.cpp)
target_link_libraries(spike_hid PRIVATE kacheldevice)
