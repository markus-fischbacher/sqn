cmake_minimum_required(VERSION 3.22)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/SqnVersion.cmake)
project(sqn_core_project VERSION ${SQN_VERSION} LANGUAGES C CXX)

# Standalone (cmake -S core) or add_subdirectory(core) from the root project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(SQN_CORE_STANDALONE ON)
else()
    set(SQN_CORE_STANDALONE OFF)
endif()

if(SQN_CORE_STANDALONE)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    if(APPLE)
        # Apple Silicon only (no Intel, no Universal Binary).
        set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "" FORCE)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SQN_X86_LEVEL "" CACHE STRING
    "Optional x86-64 level for measurements, e.g. x86-64-v2 or x86-64-v3 (empty = compiler default)")

# Rules for the same sound on every system (see CLAUDE.md):
# no fused multiply-add, no fast-math, no -march=native.
# -fno-trapping-math and -fno-math-errno do not change any result. They only
# tell the compiler that we never read FP exception flags or errno, which lets
# GCC vectorize the branch-free own math (Clang does this by default).
add_library(sqn_flags INTERFACE)
if(MSVC)
    target_compile_options(sqn_flags INTERFACE /fp:precise)
else()
    target_compile_options(sqn_flags INTERFACE -ffp-contract=off -fno-fast-math -fno-math-errno -fno-trapping-math)
    if(SQN_X86_LEVEL AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(sqn_flags INTERFACE -march=${SQN_X86_LEVEL})
    endif()
endif()

# AddressSanitizer + UndefinedBehaviorSanitizer for the core and its tests (any UB aborts). Used by the sanitizer CI job
# and for local runs: cmake -S core -B build-asan -DSQN_SANITIZE=ON
option(SQN_SANITIZE "Build the core with ASan and UBSan" OFF)
if(SQN_SANITIZE AND NOT MSVC)
    target_compile_options(sqn_flags INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    target_link_options(sqn_flags INTERFACE -fsanitize=address,undefined)
endif()

# RealtimeSanitizer (clang >= 20): the rtsan test runs Synth::process() in a real-time scope, any malloc/lock aborts.
# Not combinable with ASan. cmake -S core -B build-rtsan -DSQN_RTSAN=ON (CC=clang-20 CXX=clang++-20)
option(SQN_RTSAN "Build the core with RealtimeSanitizer (clang >= 20)" OFF)
if(SQN_RTSAN AND NOT SQN_SANITIZE AND NOT MSVC)
    target_compile_options(sqn_flags INTERFACE -fsanitize=realtime -fno-omit-frame-pointer -g)
    target_link_options(sqn_flags INTERFACE -fsanitize=realtime)
endif()

# Warning flags are private to the core targets (consumers like JUCE targets must not inherit them).
add_library(sqn_warnings INTERFACE)
if(MSVC)
    target_compile_options(sqn_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(sqn_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

# Factory presets (presets/factory/*.sqnpatch) are embedded as text: the files are the single source of the built-in
# presets. Order = menu order (Init first). A change of a file re-runs cmake and regenerates the include.
# The bank (PLAN-phase3 package 10) follows the first four, by category as in the browser, then as in presets/factory/bank.json.
# The same order as programPresetIds() (core/src/preset_library.cpp): a new preset goes to the end.
set(SQN_BANK_PRESETS
    fold-kick
    burst-clap wire-snare tin-lid clay-circle
    deep-current attractor-reese tunnel-roll jaw-motor floor-weight heavy-tally
    vowel-line accent-acid wide-dawn stiff-wire amber-tine dew-thread
    binary-stairs triple-lift night-gears
    dub-chord corner-organ grim-swirl
    golden-mist cellar-weather bit-fence slow-quilt
    countdown-riser last-bounce wrist-wax
    # programs 35 and up: a second round, by category again (from the next release on append only)
    bridge-pair chrome-gills creased-iron dark-terrain dovetail-joint four-stroke hydraulic-press lockstep-reese
    moving-bridge night-bittern phantom-keel pillow-pump rolling-bwah taut-hide trefoil-turn
    anthracite-needle bent-blade billow-line black-halberd cane-pipe cedar-horn conch-shore crosswind-reed
    higher-wins lopsided-grin plum-mallet second-swimmer solar-bow widening-breath
    break-talker diving-light endless-stair hollow-syllables inverted-chimes long-stride plunger-parade
    rotating-hands sequin-tresillo sorting-yard steam-ratchet switchback-wire tower-moves wave-carousel
    bell-rope carousel-chord grotto-chord hushed-harmonics one-axle
    bent-horizon caesura clap-silk coal-window counterweight deep-kiln last-light season-wheel serrated-silk
    side-door slatted-sunlight still-point swaying-reeds tidal-press tide-organ tiered-dawn warm-chimney)
set(SQN_FACTORY_PRESETS init kick bass arp pad ${SQN_BANK_PRESETS})
set(SQN_FACTORY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory)
set(SQN_FACTORY_INC ${CMAKE_CURRENT_BINARY_DIR}/generated/factory_presets.inc)
set(_sqn_inc "")
foreach(_id IN LISTS SQN_FACTORY_PRESETS)
    file(READ ${SQN_FACTORY_DIR}/${_id}.sqnpatch _bytes)
    string(APPEND _sqn_inc "{\"${_id}\", R\"SQNPATCH(${_bytes})SQNPATCH\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_FACTORY_DIR}/${_id}.sqnpatch)
endforeach()
file(GENERATE OUTPUT ${SQN_FACTORY_INC} CONTENT "${_sqn_inc}")

# Start templates (presets/templates/*.sqnpatch, the choice shown for a new patch) are embedded the same way. Order = picker order.
set(SQN_TEMPLATES heartbeat waterdrop siren arpeggio rollercoaster piano distortion inverse gravity finalboss empty)
set(SQN_TEMPLATES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../presets/templates)
set(SQN_TEMPLATES_INC ${CMAKE_CURRENT_BINARY_DIR}/generated/template_presets.inc)
set(_sqn_tpl_inc "")
foreach(_id IN LISTS SQN_TEMPLATES)
    file(READ ${SQN_TEMPLATES_DIR}/${_id}.sqnpatch _bytes)
    string(APPEND _sqn_tpl_inc "{\"${_id}\", R\"SQNPATCH(${_bytes})SQNPATCH\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_TEMPLATES_DIR}/${_id}.sqnpatch)
endforeach()
file(GENERATE OUTPUT ${SQN_TEMPLATES_INC} CONTENT "${_sqn_tpl_inc}")

# Whole sounds of the library that are not start templates (PLAN-phase3 package 5), embedded for the library only.
# presets/templates/draft is never embedded.
set(SQN_LIBRARY_SOUNDS fm-bell fm-bass marimba membrane-tom cheby-lead hihat-808 noise-hat log-riser shepard-riser
    golden-melody euclid-perc doppler pump-pad)
set(SQN_LIBRARY_SOUNDS_INC ${CMAKE_CURRENT_BINARY_DIR}/generated/library_sounds.inc)
set(_sqn_snd_inc "")
foreach(_id IN LISTS SQN_LIBRARY_SOUNDS)
    file(READ ${SQN_TEMPLATES_DIR}/${_id}.sqnpatch _bytes)
    string(APPEND _sqn_snd_inc "{\"${_id}\", R\"SQNPATCH(${_bytes})SQNPATCH\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_TEMPLATES_DIR}/${_id}.sqnpatch)
endforeach()
file(GENERATE OUTPUT ${SQN_LIBRARY_SOUNDS_INC} CONTENT "${_sqn_snd_inc}")

# Whole sounds of the library: templates and library sounds with their companion file (SPEC-presetverwaltung section 2).
file(READ ${SQN_TEMPLATES_DIR}/sounds.json _bytes)
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/sounds_json.inc CONTENT "R\"SQNSOUNDS(${_bytes})SQNSOUNDS\"")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_TEMPLATES_DIR}/sounds.json)

# Built-in themes (themes/*.json) are embedded as text too: the files are the single source (id = file name). Order = menu order.
set(SQN_BUILTIN_THEMES neon-cyber industrial oszilloskop)
set(SQN_THEMES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../themes)
set(SQN_THEMES_INC ${CMAKE_CURRENT_BINARY_DIR}/generated/builtin_themes.inc)
set(_sqn_theme_inc "")
foreach(_id IN LISTS SQN_BUILTIN_THEMES)
    file(READ ${SQN_THEMES_DIR}/${_id}.json _bytes)
    string(APPEND _sqn_theme_inc "{\"${_id}\", R\"SQNTHEME(${_bytes})SQNTHEME\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_THEMES_DIR}/${_id}.json)
endforeach()
file(GENERATE OUTPUT ${SQN_THEMES_INC} CONTENT "${_sqn_theme_inc}")

# Built-in blocks (blocks/*.sqnblock, docs/SPEC-bausteine-v0.1.md) are embedded the same way (id = file name). Order = menu order.
set(SQN_BUILTIN_BLOCKS heartbeat waterdrop softclip
    fmbell fmbass marimba membrane cheby pump euclid goldenwalk beatrise
    pitchdrop wavefold noiseburst highpass snare randsteps drift fmbellglide)
set(SQN_BLOCKS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../blocks)
set(SQN_BLOCKS_INC ${CMAKE_CURRENT_BINARY_DIR}/generated/builtin_blocks.inc)
set(_sqn_block_inc "")
foreach(_id IN LISTS SQN_BUILTIN_BLOCKS)
    file(READ ${SQN_BLOCKS_DIR}/${_id}.sqnblock _bytes)
    string(APPEND _sqn_block_inc "{\"${_id}\", R\"SQNBLOCK(${_bytes})SQNBLOCK\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SQN_BLOCKS_DIR}/${_id}.sqnblock)
endforeach()
file(GENERATE OUTPUT ${SQN_BLOCKS_INC} CONTENT "${_sqn_block_inc}")

add_library(sqn_core STATIC
    src/errors.cpp
    src/formula.cpp
    src/exec.cpp
    src/random_ops.cpp
    src/waves.cpp
    src/engine.cpp
    src/engine_nodes.cpp
    src/patches.cpp
    src/document.cpp
    src/commands.cpp
    src/session.cpp
    src/cost.cpp
    src/effects.cpp
    src/scale.cpp
    src/host_params.cpp
    src/json.cpp
    src/patch_file.cpp
    src/ui_logic.cpp
    src/formula_assist.cpp
    src/markdown.cpp
    src/theme.cpp
    src/curves.cpp
    src/graph.cpp
    src/graph_route.cpp
    src/graph_arrange.cpp
    src/graph_splice.cpp
    src/graph_delete.cpp
    src/number_knob.cpp
    src/blocks.cpp
    src/clock_clicks.cpp
    src/preset_library.cpp
    src/preset_session.cpp
    src/preset_files.cpp
    src/sounds.cpp
    src/preview.cpp
)
add_library(sqn::core ALIAS sqn_core)
target_include_directories(sqn_core PUBLIC include)
target_include_directories(sqn_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(sqn_core PUBLIC sqn_flags)
target_link_libraries(sqn_core PRIVATE $<BUILD_INTERFACE:sqn_warnings>)

# The MCP server (docs/SPEC-mcp-v0.1.md): HTTP, JSON-RPC, token and sockets, without JUCE. A library of its own, so
# nothing that only renders sound links a socket.
find_package(Threads REQUIRED)
add_library(sqn_mcp STATIC
    src/mcp/http.cpp
    src/mcp/text.cpp
    src/mcp/token.cpp
    src/mcp/hub.cpp
    src/mcp/tools.cpp
    src/mcp/tools_common.cpp
    src/mcp/tools_read.cpp
    src/mcp/tools_patch.cpp
    src/mcp/tools_library.cpp
    src/mcp/tools_render.cpp
    src/mcp/sound.cpp
    src/mcp/picture.cpp
    src/mcp/tools_draft.cpp
    src/mcp/proposals.cpp
    src/mcp/changes.cpp
    src/mcp/schema.cpp
    src/mcp/resources.cpp
    src/mcp/endpoint.cpp
    src/mcp/server.cpp
)
add_library(sqn::mcp ALIAS sqn_mcp)
target_include_directories(sqn_mcp PRIVATE tools)  # render_lib.h: the measurements of render_preview
target_link_libraries(sqn_mcp PUBLIC sqn_core Threads::Threads)
target_link_libraries(sqn_mcp PRIVATE $<BUILD_INTERFACE:sqn_warnings>)
if(WIN32)
    target_link_libraries(sqn_mcp PRIVATE ws2_32 bcrypt)
endif()

add_executable(sqn_bench bench/bench_main.cpp)
target_link_libraries(sqn_bench PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_bench PRIVATE bench)
target_compile_definitions(sqn_bench PRIVATE
    SQN_COMPILER_ID="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
    SQN_BUILD_FLAGS="${CMAKE_BUILD_TYPE} x86-level=${SQN_X86_LEVEL}")

# Offline render tool: patch + note script -> WAV + report (peak, true peak, LUFS, DC, hash). Measurement tests use the same header.
add_executable(sqn_render tools/sqn_render.cpp)
target_link_libraries(sqn_render PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_render PRIVATE tools)

# Preset level normalization: measures presets/factory with the protocol note and writes patch_gain_db (--apply).
# Re-normalize to new targets: cmake --build build --target normalize_presets   (targets: see tools/sqn_levels.cpp)
add_executable(sqn_levels tools/sqn_levels.cpp)
target_link_libraries(sqn_levels PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_levels PRIVATE tools)
add_custom_target(normalize_presets COMMAND sqn_levels --dir ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --apply DEPENDS sqn_levels
    COMMENT "Normalizing the master gain of presets/factory")
add_test(NAME sqn_template_levels COMMAND sqn_levels --dir ${CMAKE_CURRENT_SOURCE_DIR}/../presets/templates --check)
add_test(NAME sqn_factory_levels COMMAND sqn_levels --dir ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --check)

# Listening folder for the Phase 1 decisions (levels, aliasing, filter variants, Arp, clicks): WAV files plus one offline page.
# Listening material for the damping of the band-limited waves (SPEC v2, L12): core/tools/hoermappe_wellen.sh
add_executable(sqn_wave_hoermappe tools/sqn_wave_hoermappe.cpp)
target_link_libraries(sqn_wave_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_wave_hoermappe PRIVATE tools)

# cmake --build build/product --target hoermappe   -> build/hoermappe/index.html
add_executable(sqn_hoermappe tools/sqn_hoermappe.cpp)
target_link_libraries(sqn_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_hoermappe PRIVATE tools bench)
target_compile_definitions(sqn_hoermappe PRIVATE SQN_HOERMAPPE_TEMPLATE="${CMAKE_CURRENT_SOURCE_DIR}/tools/hoermappe.html.in")
add_custom_target(hoermappe COMMAND sqn_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_CURRENT_SOURCE_DIR}/../build/hoermappe
    DEPENDS sqn_hoermappe COMMENT "Rendering the listening folder into build/hoermappe")

# Listening files of the dice (package 6): WAV, patch files and levels.txt, no page, no ctest.
#   cmake --build build/coreonly --target hoermappe_wuerfel   -> build/hoermappe-wuerfel
add_executable(sqn_dice_hoermappe tools/sqn_dice_hoermappe.cpp)
target_link_libraries(sqn_dice_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_dice_hoermappe PRIVATE tools)
add_custom_target(hoermappe_wuerfel COMMAND sqn_dice_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_CURRENT_SOURCE_DIR}/../build/hoermappe-wuerfel
    DEPENDS sqn_dice_hoermappe COMMENT "Rendering the dice listening files into build/hoermappe-wuerfel")
#   cmake --build build/coreonly --target hoermappe_wuerfel_netz   -> build/hoermappe-wuerfel-netz (with the safety net, list.json)
add_custom_target(hoermappe_wuerfel_netz COMMAND sqn_dice_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_CURRENT_SOURCE_DIR}/../build/hoermappe-wuerfel-netz --net 1
    DEPENDS sqn_dice_hoermappe COMMENT "Rendering the dice listening files, with the safety net, into build/hoermappe-wuerfel-netz")
add_custom_target(hoermappe_wuerfel_2 COMMAND sqn_dice_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_CURRENT_SOURCE_DIR}/../build/hoermappe-wuerfel-2 --more 1
    DEPENDS sqn_dice_hoermappe COMMENT "Rendering the listening files of stab and FX into build/hoermappe-wuerfel-2")

# PROTOTYPE listening page for candidate science-pack blocks (presets/science-draft, NOT embedded in the plug-in; no ctest).
#   cmake --build build --target hoermappe_bausteine   -> <build>/hoermappe-bausteine/index.html
add_executable(sqn_science_hoermappe tools/sqn_science_hoermappe.cpp)
target_link_libraries(sqn_science_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_science_hoermappe PRIVATE tools)
target_compile_definitions(sqn_science_hoermappe PRIVATE SQN_SCIENCE_HOERMAPPE_TEMPLATE="${CMAKE_CURRENT_SOURCE_DIR}/tools/science_hoermappe.html.in")
add_custom_target(hoermappe_bausteine COMMAND sqn_science_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/science-draft --out ${CMAKE_BINARY_DIR}/hoermappe-bausteine
    DEPENDS sqn_science_hoermappe COMMENT "Rendering the science-pack listening page into ${CMAKE_BINARY_DIR}/hoermappe-bausteine")

# Listening page for the macro proposals of the factory presets and start templates (no ctest).
#   cmake --build build --target hoermappe_macros   -> <build>/macro-vorschlag/index.html
add_executable(sqn_macro_hoermappe tools/sqn_macro_hoermappe.cpp)
target_link_libraries(sqn_macro_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_macro_hoermappe PRIVATE tools)
target_compile_definitions(sqn_macro_hoermappe PRIVATE SQN_MACRO_HOERMAPPE_TEMPLATE="${CMAKE_CURRENT_SOURCE_DIR}/tools/macro_hoermappe.html.in")
add_custom_target(hoermappe_macros COMMAND sqn_macro_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets --out ${CMAKE_BINARY_DIR}/macro-vorschlag
    DEPENDS sqn_macro_hoermappe COMMENT "Rendering the macro listening page into ${CMAKE_BINARY_DIR}/macro-vorschlag")

enable_testing()

# Row coverage of the hand-test protocol (tools/protocol/row_cover.h): the root project sets this for everything; core built on its own
# (the sanitizer and Linux CI jobs) sets it here.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_compile_definitions(SQN_ROWS_DIR="${CMAKE_BINARY_DIR}/rows")
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../tools/protocol)
endif()
add_executable(sqn_core_tests tests/tests.cpp)
target_link_libraries(sqn_core_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_core_tests PRIVATE bench)
add_test(NAME sqn_core_tests COMMAND sqn_core_tests)

# The effect listening folder (docs/PLAN-testautomatik.md package 2): WAV files of the effect defaults and listening examples, index.md, and
# the measurements that make the judged state a regression check (level jump on enabling, clicks, tails, NaN). Output: <build>/hoermappe-effekte.
#   cmake --build build/product --target hoermappe_effekte   (also runs as ctest sqn_fx_hoermappe)
add_executable(sqn_fx_hoermappe tools/sqn_fx_hoermappe.cpp)
target_link_libraries(sqn_fx_hoermappe PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_fx_hoermappe PRIVATE tools)
target_compile_definitions(sqn_fx_hoermappe PRIVATE SQN_FX_HOERMAPPE_TEMPLATE="${CMAKE_CURRENT_SOURCE_DIR}/tools/fx_hoermappe.html.in")
add_custom_target(hoermappe_effekte COMMAND sqn_fx_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_BINARY_DIR}/hoermappe-effekte
    DEPENDS sqn_fx_hoermappe COMMENT "Rendering the effect listening folder into ${CMAKE_BINARY_DIR}/hoermappe-effekte")
add_test(NAME sqn_fx_hoermappe COMMAND sqn_fx_hoermappe --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory --out ${CMAKE_BINARY_DIR}/hoermappe-effekte)

# Voices, modes, pitch bend, tuning, host transport (package 4).
add_executable(sqn_voices_tests tests/voices_tests.cpp)
target_link_libraries(sqn_voices_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_voices_tests COMMAND sqn_voices_tests)

# Operators of language version 2 (SPEC-formelsprache-v2.0): golden values from the Python reimplementation, totality,
# seeds, voices, patch versions, sample rates.
add_executable(sqn_operators_v2_tests tests/operators_v2_test.cpp)
target_link_libraries(sqn_operators_v2_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_operators_v2_tests COMMAND sqn_operators_v2_tests)

# Band-limited waves (SPEC v2 section 5): tables against Python, aliasing also while gliding, block sizes, voices, levels.
add_executable(sqn_waves_tests tests/waves_test.cpp)
target_link_libraries(sqn_waves_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_waves_tests PRIVATE bench)
add_test(NAME sqn_waves_tests COMMAND sqn_waves_tests)

# Slot bypass (mute): neutral value per role, fade, patch file field, command.
add_executable(sqn_bypass_tests tests/bypass_tests.cpp)
target_link_libraries(sqn_bypass_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_bypass_tests COMMAND sqn_bypass_tests)

# Note-Index role, scale table (package 4, step c).
add_executable(sqn_noteindex_tests tests/noteindex_tests.cpp)
target_link_libraries(sqn_noteindex_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_noteindex_tests COMMAND sqn_noteindex_tests)

# Mod wheel and sustain pedal (package 15, SPEC 1.1.1).
add_executable(sqn_sustain_tests tests/sustain_tests.cpp)
target_link_libraries(sqn_sustain_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_sustain_tests COMMAND sqn_sustain_tests)

# A whole patch changes while notes sound, and formula edits under held notes (Phase 3, package 7a).
add_executable(sqn_patch_change_tests tests/patch_change_tests.cpp)
target_link_libraries(sqn_patch_change_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_patch_change_tests COMMAND sqn_patch_change_tests)

# Command layer: random command sequences with undo/redo, gestures, publishing, broken formulas.
add_executable(sqn_command_tests tests/commands_test.cpp)
target_link_libraries(sqn_command_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_command_tests COMMAND sqn_command_tests)

# Morph nodes and the XY pad (Phase 2, package 2).
add_executable(sqn_morph_tests tests/morph_tests.cpp)
target_link_libraries(sqn_morph_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_morph_tests COMMAND sqn_morph_tests)

# Filter types, unison, output stage, automatic oversampling (package 4, step b).
add_executable(sqn_sound_tests tests/sound_tests.cpp)
target_link_libraries(sqn_sound_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_sound_tests COMMAND sqn_sound_tests)

# Measurement tests (package 10): level, DC, clicks, sample rates, block sizes, aliasing sweep, reference renders.
add_executable(sqn_measure_tests tests/measure_tests.cpp)
target_link_libraries(sqn_measure_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_measure_tests PRIVATE bench tools)
target_compile_definitions(sqn_measure_tests PRIVATE SQN_RENDERS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/renders" SQN_PRESETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory")
add_test(NAME sqn_measure_tests COMMAND sqn_measure_tests)

# Every shipped sound at several sample rates and block sizes (finite, ceiling, same bits). `sqn_sweep_tests --full` runs all
# combinations (nightly).
add_executable(sqn_sweep_tests tests/sweep_tests.cpp)
target_link_libraries(sqn_sweep_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_sweep_tests COMMAND sqn_sweep_tests)

# Deliberate re-approval of the reference renders (hash + report per reference patch): cmake --build build --target approve_renders
add_custom_target(approve_renders COMMAND sqn_render --approve ${CMAKE_CURRENT_SOURCE_DIR}/tests/renders --presets ${CMAKE_CURRENT_SOURCE_DIR}/../presets/factory
    COMMAND sqn_science_pack_tests --approve ${CMAKE_CURRENT_SOURCE_DIR}/tests/renders DEPENDS sqn_render sqn_science_pack_tests
    COMMENT "Writing reference renders to core/tests/renders")

# Live markers: snapshot (writer/reader) and what the engine writes into it.
find_package(Threads REQUIRED)
add_executable(sqn_live_tests tests/live_tests.cpp)
target_link_libraries(sqn_live_tests PRIVATE sqn_core sqn_warnings Threads::Threads)
add_test(NAME sqn_live_tests COMMAND sqn_live_tests)

# The CPU meter and the MIDI lamp's data (sqn/status_meters.h).
add_executable(sqn_status_meters_tests tests/status_meters_tests.cpp)
target_link_libraries(sqn_status_meters_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_status_meters_tests COMMAND sqn_status_meters_tests)

# Real-time scope run (checks something only with -DSQN_RTSAN=ON and clang >= 20, else it just renders).
add_executable(sqn_rtsan_tests tests/rtsan_test.cpp)
target_link_libraries(sqn_rtsan_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_rtsan_tests COMMAND sqn_rtsan_tests)

# A macro that drives the filter resonance (patch format 5).
add_executable(sqn_resonance_tests tests/resonance_tests.cpp)
target_link_libraries(sqn_resonance_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_resonance_tests COMMAND sqn_resonance_tests)

# The patch setting "start of the oscillation: varying" (patch format 5).
add_executable(sqn_start_phase_tests tests/start_phase_tests.cpp)
target_link_libraries(sqn_start_phase_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_start_phase_tests COMMAND sqn_start_phase_tests)

# Effects: chorus, delay, reverb (Phase 2, package 11).
add_executable(sqn_effects_tests tests/effects_tests.cpp)
target_link_libraries(sqn_effects_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_effects_tests COMMAND sqn_effects_tests)

# Cost rule: estimate, limit on voices, rejection, Session status (package 3). Calibration is local: sqn_bench --cost.
add_executable(sqn_cost_tests tests/cost_tests.cpp)
target_link_libraries(sqn_cost_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_cost_tests PRIVATE bench)
target_compile_definitions(sqn_cost_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_cost_tests COMMAND sqn_cost_tests)

# Host parameter list: IDs and order are frozen (core/tests/host_param_ids.txt).
add_executable(sqn_host_params_tests tests/host_params_test.cpp)
target_link_libraries(sqn_host_params_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_host_params_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_host_params_tests COMMAND sqn_host_params_tests)

# Patch file format: round trip, exact floats, malformed input, versions, reference and archive files.
add_executable(sqn_patch_tests tests/patch_test.cpp)
target_link_libraries(sqn_patch_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_patch_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_patch_tests COMMAND sqn_patch_tests)

# Non-visual UI logic (package 8): texts, error ranges, used knobs, built-in presets, Init level.
add_executable(sqn_ui_logic_tests tests/ui_logic_test.cpp)
target_link_libraries(sqn_ui_logic_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_ui_logic_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_ui_logic_tests COMMAND sqn_ui_logic_tests)

# Every macro and knob name that ships has an English word (sqn/param_names.h).
add_executable(sqn_param_names_tests tests/param_names_test.cpp)
target_link_libraries(sqn_param_names_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_param_names_tests PRIVATE src)  # the dice recipes
target_compile_definitions(sqn_param_names_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_param_names_tests COMMAND sqn_param_names_tests)

# Error catalogue: example formulas must produce their IDs, help pages must exist.
add_executable(sqn_error_catalog_tests tests/error_catalog_test.cpp)
target_link_libraries(sqn_error_catalog_tests PRIVATE sqn_mcp sqn_warnings)
target_compile_definitions(sqn_error_catalog_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_error_catalog_tests COMMAND sqn_error_catalog_tests)

# Generated files (error_catalog.h, docs/help/*/errors) must be up to date with core/errors/errors.json.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME sqn_mcp_tools_generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_mcp_tools.py --check)
    add_test(NAME sqn_error_catalog_generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_errors.py --check)
    add_test(NAME sqn_operators_v2_golden COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/ref_operators_v2.py --check)
    add_test(NAME sqn_reference_generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_reference.py --check)
endif()

# Function reference (core/reference/functions.json): every parser name has an entry, every example compiles, pages exist.
add_executable(sqn_reference_tests tests/reference_test.cpp)
target_link_libraries(sqn_reference_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_reference_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_reference_tests COMMAND sqn_reference_tests)

# Curve display per role: sampling a compiled formula, handles and dragging (Phase 2, package 7).
add_executable(sqn_graph_tests tests/graph_test.cpp)
target_link_libraries(sqn_graph_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_graph_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_graph_tests COMMAND sqn_graph_tests)

# "Turn number into a knob": the rules, and bit-identical sound for every number of every factory preset and template.
add_executable(sqn_number_knob_tests tests/number_knob_test.cpp)
target_link_libraries(sqn_number_knob_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_number_knob_tests PRIVATE tools)
target_compile_definitions(sqn_number_knob_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_number_knob_tests COMMAND sqn_number_knob_tests)

# "Arrange" in the canvas, by numbers over every preset and large generated patches.
add_executable(sqn_arrange_tests tests/arrange_test.cpp)
target_link_libraries(sqn_arrange_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_arrange_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_arrange_tests COMMAND sqn_arrange_tests)

# The dice core (SPEC-wuerfel, package 6).
target_sources(sqn_core PRIVATE src/dice.cpp src/dice_new.cpp src/dice_mutate.cpp src/dice_recipes.cpp src/dice_patch.cpp src/dice_net.cpp)
add_executable(sqn_dice_tests tests/dice_test.cpp)
target_link_libraries(sqn_dice_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_dice_tests PRIVATE tools)
target_compile_definitions(sqn_dice_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_dice_tests COMMAND sqn_dice_tests)

# The safety net of the dice (package 7): every check, and a small sample through the whole net.
add_executable(sqn_dice_net_tests tests/dice_net_test.cpp)
target_link_libraries(sqn_dice_net_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_dice_net_tests PRIVATE tools)
add_test(NAME sqn_dice_net_tests COMMAND sqn_dice_net_tests)
# The 10 000 throws of the gate, a tool run (core/tools/sqn_dice_net_run.cpp, summed up by dice_net_report.py).
add_executable(sqn_dice_net_run tools/sqn_dice_net_run.cpp)
target_link_libraries(sqn_dice_net_run PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_dice_net_run PRIVATE tools)

add_executable(sqn_curves_tests tests/curves_test.cpp)
target_link_libraries(sqn_curves_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_curves_tests COMMAND sqn_curves_tests)

add_executable(sqn_formula_assist_tests tests/formula_assist_test.cpp)
target_link_libraries(sqn_formula_assist_tests PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_formula_assist_tests COMMAND sqn_formula_assist_tests)

# Fuzzing (see fuzz/README.md): deterministic seeded run for ctest.
add_executable(sqn_fuzz_run fuzz/fuzz_main.cpp)
target_link_libraries(sqn_fuzz_run PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_fuzz_run COMMAND sqn_fuzz_run)

# The libFuzzer entry point plus a plain main: replays the seed corpus (and saved crash files) on every compiler.
add_executable(sqn_fuzz_replay fuzz/fuzz_libfuzzer.cpp fuzz/fuzz_replay.cpp)
target_link_libraries(sqn_fuzz_replay PRIVATE sqn_core sqn_warnings)
add_test(NAME sqn_fuzz_corpus COMMAND sqn_fuzz_replay ${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus)

# The HTTP and JSON-RPC parsers of the MCP server: seeded run (and the libFuzzer target below).
add_executable(sqn_mcp_fuzz_run fuzz/fuzz_mcp.cpp)
target_link_libraries(sqn_mcp_fuzz_run PRIVATE sqn_mcp sqn_warnings)
target_compile_definitions(sqn_mcp_fuzz_run PRIVATE SQN_FUZZ_MAIN)
add_test(NAME sqn_mcp_fuzz_run COMMAND sqn_mcp_fuzz_run)

# libFuzzer harness: only where the compiler supports -fsanitize=fuzzer (Linux clang, Homebrew LLVM; not AppleClang).
# Use together with -DSQN_SANITIZE=ON. Run: build/sqn_fuzz_libfuzzer fuzz/corpus -max_total_time=60
option(SQN_FUZZ_LIBFUZZER "Build the libFuzzer harness" OFF)
if(SQN_FUZZ_LIBFUZZER)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer")
    check_cxx_source_compiles("#include <cstddef>\n#include <cstdint>\nextern \"C\" int LLVMFuzzerTestOneInput(const uint8_t*, size_t) { return 0; }" SQN_HAS_LIBFUZZER)
    unset(CMAKE_REQUIRED_FLAGS)
    if(SQN_HAS_LIBFUZZER)
        add_executable(sqn_fuzz_libfuzzer fuzz/fuzz_libfuzzer.cpp)
        target_link_libraries(sqn_fuzz_libfuzzer PRIVATE sqn_core sqn_warnings)
        target_compile_options(sqn_fuzz_libfuzzer PRIVATE -fsanitize=fuzzer-no-link)
        target_link_options(sqn_fuzz_libfuzzer PRIVATE -fsanitize=fuzzer)
        add_executable(sqn_mcp_fuzz_libfuzzer fuzz/fuzz_mcp.cpp)
        target_link_libraries(sqn_mcp_fuzz_libfuzzer PRIVATE sqn_mcp sqn_warnings)
        target_compile_options(sqn_mcp_fuzz_libfuzzer PRIVATE -fsanitize=fuzzer-no-link)
        target_link_options(sqn_mcp_fuzz_libfuzzer PRIVATE -fsanitize=fuzzer)
    else()
        message(WARNING "SQN_FUZZ_LIBFUZZER: this compiler has no -fsanitize=fuzzer (AppleClang?), harness not built. See core/fuzz/README.md")
    endif()
endif()

# The MCP tools and resources (SPEC-mcp sections 5, 6, 8) through the protocol, without sockets.
add_executable(sqn_mcp_tool_tests tests/mcp_tool_tests.cpp)
target_link_libraries(sqn_mcp_tool_tests PRIVATE sqn_mcp sqn_warnings)
target_include_directories(sqn_mcp_tool_tests PRIVATE src/mcp)  # sound.h: stereo values no patch produces
add_test(NAME sqn_mcp_tool_tests COMMAND sqn_mcp_tool_tests ${CMAKE_CURRENT_BINARY_DIR}/mcp-tool-tests-user)

# The guard for unreleased changes of an AI (SPEC-mcp 3.4): engine and session.
add_executable(sqn_guard_tests tests/guard_tests.cpp)
target_link_libraries(sqn_guard_tests PRIVATE sqn_mcp sqn_warnings)
add_test(NAME sqn_guard_tests COMMAND sqn_guard_tests)

# The MCP server without a DAW: protocol, the negative tests of SPEC-mcp section 9, real sockets on 127.0.0.1 (free ports).
add_executable(sqn_mcp_tests tests/mcp_tests.cpp)
target_link_libraries(sqn_mcp_tests PRIVATE sqn_mcp sqn_warnings)
target_compile_definitions(sqn_mcp_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_mcp_tests COMMAND sqn_mcp_tests ${CMAKE_CURRENT_BINARY_DIR}/mcp-tests-user)
# The audio thread under request load (checks something only with -DSQN_RTSAN=ON; the CI job selects tests by this name).
add_test(NAME sqn_mcp_rtsan COMMAND sqn_mcp_tests ${CMAKE_CURRENT_BINARY_DIR}/mcp-rtsan-user --audio)

# Markdown reader of the help pages (JUCE-free): every feature, malformed input, all shipped pages without fallback warnings.
add_executable(sqn_markdown_tests tests/markdown_test.cpp)
target_link_libraries(sqn_markdown_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_markdown_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_markdown_tests COMMAND sqn_markdown_tests)

# The help as a whole: both languages alike, no dead link, every formula example compiles and sounds.
add_executable(sqn_help_tests tests/help_test.cpp)
target_link_libraries(sqn_help_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_help_tests PRIVATE tools)
target_compile_definitions(sqn_help_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_help_tests COMMAND sqn_help_tests)

# Theme loader (JUCE-free): format, limits, fallbacks, catalogue, and the contrast rule for the shipped themes (SPEC-themes).
# Blocks: loader limits, calls in formulas, copies in the patch, insertion, reference renders of the built-in blocks.
add_executable(sqn_blocks_tests tests/blocks_test.cpp)
target_link_libraries(sqn_blocks_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_blocks_tests PRIVATE tools)
target_compile_definitions(sqn_blocks_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_blocks_tests COMMAND sqn_blocks_tests)

# Preset management: categories, search, the user folder, the file actions (no data loss), favourites, program list, origin and A/B.
add_executable(sqn_preset_tests tests/preset_test.cpp)
target_link_libraries(sqn_preset_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_preset_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_preset_tests COMMAND sqn_preset_tests)

# Science pack content (PLAN-phase3 package 5): every block file (also blocks/draft, not embedded) and every whole sound loads,
# sounds, has texts, a reference render and a help page; knob extremes; cost; approved drafts render bit-identical.
add_executable(sqn_science_pack_tests tests/science_pack_tests.cpp)
target_link_libraries(sqn_science_pack_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_science_pack_tests PRIVATE tools)
target_compile_definitions(sqn_science_pack_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_science_pack_tests COMMAND sqn_science_pack_tests)
if(Python3_Interpreter_FOUND)
    add_test(NAME sqn_block_help_generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_block_help.py --check)
endif()

# Preset bank (PLAN-phase3 package 10): level, NaN, DC, mono below 150 Hz, clicks, aliasing, macro extremes and reference
# renders of the bank in presets/factory and of candidates in presets/draft (not embedded in the plug-in, not in the DAW
# program list). --apply levels them.   cmake --build build --target hoermappe_bank   -> build/hoermappe-bank
add_executable(sqn_bank_tests tests/bank_tests.cpp)
target_link_libraries(sqn_bank_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_bank_tests PRIVATE tools bench)
target_compile_definitions(sqn_bank_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
# One ctest per preset, so they run side by side.
foreach(_id IN LISTS SQN_BANK_PRESETS)
    add_test(NAME sqn_bank_${_id} COMMAND sqn_bank_tests --only ${_id})
endforeach()
set(_sqn_draft_dir ${CMAKE_CURRENT_SOURCE_DIR}/../presets/draft)
file(GLOB _sqn_drafts CONFIGURE_DEPENDS ${_sqn_draft_dir}/*.sqnpatch)
foreach(_file IN LISTS _sqn_drafts)
    get_filename_component(_id ${_file} NAME_WE)
    add_test(NAME sqn_draft_${_id} COMMAND sqn_bank_tests --dir ${_sqn_draft_dir} --only ${_id})
endforeach()
# The two folders and their bank.json agree (also when presets/draft is empty).
add_test(NAME sqn_bank_folder COMMAND sqn_bank_tests --folder)
add_test(NAME sqn_factory_clicks COMMAND sqn_bank_tests --builtin-clicks)
add_test(NAME sqn_draft_folder COMMAND sqn_bank_tests --dir ${_sqn_draft_dir} --folder)
# Under `ctest -j` the long ones start first.
set_tests_properties(sqn_dice_net_tests sqn_fuzz_run sqn_science_pack_tests PROPERTIES COST 40)
add_custom_target(hoermappe_bank COMMAND sqn_bank_tests --listen ${CMAKE_CURRENT_SOURCE_DIR}/../build/hoermappe-bank
    DEPENDS sqn_bank_tests COMMENT "Rendering the preset bank into build/hoermappe-bank")

add_executable(sqn_theme_tests tests/theme_test.cpp)
target_link_libraries(sqn_theme_tests PRIVATE sqn_core sqn_warnings)
target_compile_definitions(sqn_theme_tests PRIVATE SQN_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME sqn_theme_tests COMMAND sqn_theme_tests)
