find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network Multimedia)
add_library(stud_ui_notifications STATIC
    src/notifications.cpp
)
target_include_directories(stud_ui_notifications PUBLIC src)
target_link_libraries(stud_ui_notifications PUBLIC Qt6::Core Qt6::DBus Qt6::Network stud_config)
# Notifications name their desktop entry, which is the application id.
target_compile_definitions(stud_ui_notifications PRIVATE STUD_APP_ID="${STUD_APP_ID}")

# Writes a gzipped tar by hand; see log_archive.cpp.
add_library(stud_ui_log_archive STATIC
    src/log_archive.cpp
    src/log_scrub.cpp
)
target_include_directories(stud_ui_log_archive PUBLIC src)
target_link_libraries(stud_ui_log_archive PUBLIC Qt6::Core miniz)

# What Stud 1.x left behind, removed at the first 2.0 start.
add_library(stud_ui_stud1_cleanup STATIC
    src/stud1_cleanup.cpp
)
target_include_directories(stud_ui_stud1_cleanup PUBLIC src)
target_link_libraries(stud_ui_stud1_cleanup PUBLIC Qt6::Core)

# Monochrome button icons that follow the colour scheme.
add_library(stud_ui_mono_icon STATIC
    src/mono_icon.cpp
)
target_include_directories(stud_ui_mono_icon PUBLIC src)
target_link_libraries(stud_ui_mono_icon PUBLIC Qt6::Widgets)

add_library(stud_ui_launch_uri STATIC
    src/launch_uri.cpp
)
target_include_directories(stud_ui_launch_uri PUBLIC src)

add_library(stud_ui_open_location STATIC
    src/open_location.cpp
)
target_include_directories(stud_ui_open_location PUBLIC src)
target_link_libraries(stud_ui_open_location PUBLIC Qt6::Gui)

add_library(stud_ui_gpu_enum STATIC
    src/gpu_enum.cpp
)
target_include_directories(stud_ui_gpu_enum PUBLIC src)
target_link_libraries(stud_ui_gpu_enum PUBLIC stud_config ${CMAKE_DL_LIBS})

# The login cookies kept in the system keyring (login_keyring.cpp).
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)

# Apple's root certificate for checking Roblox's code signature (code_signature.cpp).
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/apple_root_ca.h"
    COMMAND "${CMAKE_COMMAND}" -DIN=${CMAKE_CURRENT_SOURCE_DIR}/resources/apple-root-ca.cer -DNAME=kAppleRootCa
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/apple_root_ca.h
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_file.cmake"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/apple-root-ca.cer" "${CMAKE_SOURCE_DIR}/cmake/embed_file.cmake"
    VERBATIM)

add_library(stud_ui_mac_client STATIC
    src/mac_client.cpp
    src/code_signature.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/generated/apple_root_ca.h"
    src/customization.cpp
    src/github_mirror.cpp
    src/frame_generation.cpp
    src/fflags.cpp
    src/cpu_cores.cpp
    src/flatpak_permissions.cpp
    src/roblox_settings.cpp
)
target_include_directories(stud_ui_mac_client PUBLIC src)
target_include_directories(stud_ui_mac_client PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(stud_ui_mac_client PUBLIC Qt6::Core Qt6::Gui Qt6::Network stud_config miniz
                                         PRIVATE OpenSSL::Crypto)
target_compile_definitions(stud_ui_mac_client PRIVATE STUD_VERSION="${STUD_VERSION}" STUD_APP_ID="${STUD_APP_ID}")
# For working on Rosemary only: a Debug build made by hand runs the one this variable names. No
# release, package or CI build has it, and a foreign Rosemary gets no support.
if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND "$ENV{CI}" STREQUAL "")
    target_compile_definitions(stud_ui_mac_client PRIVATE
        STUD_FOREIGN_ROSEMARY="STUD_BREAK_ROBLOX_AND_LOSE_ALL_SUPPORT_WITH_A_FOREIGN_ROSEMARY")
endif()

add_executable(stud-ui
    src/main.cpp
    src/translations.cpp
    src/desktop_entry.cpp
    src/diagnose.cpp
    src/discord_rpc.cpp
    src/game_activity.cpp
    src/history.cpp
    src/screenshots.cpp
    src/sounds.cpp
    src/key_map.cpp
    src/controllers.cpp
    src/parallax_editor.cpp
    src/client_notifications.cpp
    src/carousel.cpp
    src/chooser.cpp
    src/settings_window.cpp
    src/settings_pages.cpp
    src/command_warning.cpp
    src/project_links.cpp
    src/cube_view.cpp
    src/cube.cpp
    src/glow.cpp
    src/logo.cpp
    src/logo_view.cpp
    src/backdrop.cpp
    src/panorama.cpp
    src/theme.cpp
    src/theme_gallery.cpp
    src/theme_preview.cpp
    src/theme_store.cpp
    src/title_bar.cpp
    src/grid_rows.cpp
    src/update_check.cpp
    src/tray.cpp
    src/loading_screen.cpp
    src/log_export.cpp
    src/launcher_portal.cpp
    src/login_keyring.cpp
    resources/resources.qrc
)
target_link_libraries(stud-ui PRIVATE Qt6::Widgets Qt6::Network Qt6::DBus Qt6::Multimedia
                                       stud_ui_gpu_enum stud_ui_notifications stud_ui_mono_icon
                                       stud_ui_launch_uri stud_ui_open_location stud_ui_log_archive
                                       stud_ui_mac_client stud_ui_stud1_cleanup PkgConfig::LIBSECRET)
# mimalloc is compiled into the launcher and replaces malloc for all of it, Qt
# included. Only its one amalgamated source is built, so none of it is installed
# and no package needs it at run time.
FetchContent_Declare(
    mimalloc
    GIT_REPOSITORY https://github.com/microsoft/mimalloc.git
    GIT_TAG        v3.7.2
    SOURCE_SUBDIR  none
)
FetchContent_MakeAvailable(mimalloc)
install(FILES "${mimalloc_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/stud/mimalloc"
        RENAME "LICENSE-mimalloc.txt")
add_library(stud_mimalloc OBJECT ${mimalloc_SOURCE_DIR}/src/static.c)
target_include_directories(stud_mimalloc PRIVATE ${mimalloc_SOURCE_DIR}/include)
# The flags mimalloc's own build gives an overriding static library.
target_compile_definitions(stud_mimalloc PRIVATE MI_MALLOC_OVERRIDE MI_STATIC_LIB)
target_compile_options(stud_mimalloc PRIVATE -w -fvisibility=hidden -ftls-model=initial-exec -fno-builtin-malloc)
find_package(Threads REQUIRED)
target_link_libraries(stud-ui PRIVATE stud_mimalloc Threads::Threads)
# KDE draws a shadow round Stud's own-titled windows from tiles it is handed (title_bar.cpp).
# Optional: without it the windows simply have none.
find_package(KF6WindowSystem QUIET)
if(KF6WindowSystem_FOUND)
    target_link_libraries(stud-ui PRIVATE KF6::WindowSystem)
    target_compile_definitions(stud-ui PRIVATE STUD_HAS_KWINDOWSYSTEM)
endif()
# Puts the loading screen at an edge of the display on Wayland (loading_screen.cpp).
# Optional: without it that setting is hidden there.
find_package(LayerShellQt QUIET)
pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
if(LayerShellQt_FOUND AND WAYLAND_CLIENT_FOUND)
    target_link_libraries(stud-ui PRIVATE LayerShellQt::Interface PkgConfig::WAYLAND_CLIENT)
    target_compile_definitions(stud-ui PRIVATE STUD_HAS_LAYERSHELL)
endif()

set_target_properties(stud-ui PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    # Function names in crash reports.
    ENABLE_EXPORTS ON
)

target_compile_definitions(stud-ui PRIVATE STUD_APP_ID="${STUD_APP_ID}" STUD_VERSION="${STUD_VERSION}")

# Shown in the session log's header. Builds from an archive without .git can
# pass -DSTUD_COMMIT=<commit>.
set(STUD_COMMIT "" CACHE STRING "Commit the source tree is, when it has no .git to ask")
add_custom_target(stud_commit
    COMMAND "${CMAKE_COMMAND}" -DSOURCE=${CMAKE_SOURCE_DIR} -DCOMMIT=${STUD_COMMIT}
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/generated/stud_commit.h
            -P "${CMAKE_SOURCE_DIR}/cmake/stud_commit.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/generated/stud_commit.h"
    VERBATIM)
add_dependencies(stud-ui stud_commit)
target_include_directories(stud-ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Only the launcher goes on PATH; Rosemary is found relative to it in libexec.
install(PROGRAMS "$<TARGET_FILE:stud-ui>"
        DESTINATION "${CMAKE_INSTALL_BINDIR}" RENAME stud)

# lupdate reads src/ into this template; Weblate starts each language from it.
# Optional, so a distro without the Linguist tools still builds, in English.
find_package(Qt6 QUIET COMPONENTS LinguistTools)
file(GLOB stud_ui_catalogues CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/i18n/stud_*.ts")
if(Qt6LinguistTools_FOUND)
    file(GLOB_RECURSE stud_ui_source_catalogue CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
    qt_add_lupdate(stud-ui
        TS_FILES "${CMAKE_CURRENT_SOURCE_DIR}/i18n/stud.ts" ${stud_ui_catalogues}
        SOURCES ${stud_ui_source_catalogue}
        OPTIONS -no-obsolete -locations none -source-language en)

    # Every catalogue Weblate adds, compiled in, so no package installs them.
    if(stud_ui_catalogues)
        qt_add_lrelease(stud-ui TS_FILES ${stud_ui_catalogues} QM_FILES_OUTPUT_VARIABLE stud_ui_qm_files)
        qt_add_resources(stud-ui "catalogues"
            PREFIX "/i18n"
            BASE "${CMAKE_CURRENT_BINARY_DIR}"
            FILES ${stud_ui_qm_files})
    endif()
elseif(stud_ui_catalogues)
    message(WARNING "ui/i18n has catalogues but Qt's Linguist tools are missing; the build will be "
                    "English only")
endif()
