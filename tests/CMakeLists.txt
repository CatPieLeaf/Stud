if(STUD_BUILD_UI)
    find_package(Qt6 REQUIRED COMPONENTS DBus Network Widgets)
    # These need desktop services and skip without them, e.g. in a chroot or CI container.
    add_executable(stud_gpu_enum_test gpu_enum_test.cpp)
    target_link_libraries(stud_gpu_enum_test PRIVATE stud_ui_gpu_enum)
    add_test(NAME gpu_enum_test COMMAND stud_gpu_enum_test)

    add_executable(stud_notifications_test notifications_test.cpp)
    target_link_libraries(stud_notifications_test PRIVATE stud_ui_notifications Qt6::DBus)
    add_test(NAME notifications_test COMMAND stud_notifications_test)

    set_tests_properties(gpu_enum_test notifications_test PROPERTIES SKIP_RETURN_CODE 77)

    # Stud 1.x's leftovers removed; 2.0's files and carried-over settings untouched.
    add_executable(stud_stud1_cleanup_test stud1_cleanup_test.cpp)
    target_link_libraries(stud_stud1_cleanup_test PRIVATE stud_ui_stud1_cleanup)
    add_test(NAME stud1_cleanup_test COMMAND stud_stud1_cleanup_test)

    # Monochrome button icons in a dark and a light scheme.
    add_executable(stud_mono_icon_test mono_icon_test.cpp ${CMAKE_SOURCE_DIR}/ui/resources/resources.qrc)
    set_target_properties(stud_mono_icon_test PROPERTIES AUTORCC ON)
    target_link_libraries(stud_mono_icon_test PRIVATE stud_ui_mono_icon)
    add_test(NAME mono_icon_test COMMAND stud_mono_icon_test)
    set_tests_properties(mono_icon_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The rounded stud, the glow behind Stud's drawings, and the flags of the server list.
    add_executable(stud_drawing_test drawing_test.cpp ${CMAKE_SOURCE_DIR}/ui/src/cube.cpp
                   ${CMAKE_SOURCE_DIR}/ui/src/glow.cpp ${CMAKE_SOURCE_DIR}/ui/src/history.cpp
                   ${CMAKE_SOURCE_DIR}/ui/src/logo.cpp ${CMAKE_SOURCE_DIR}/ui/src/backdrop.cpp
                   ${CMAKE_SOURCE_DIR}/ui/src/panorama.cpp ${CMAKE_SOURCE_DIR}/ui/src/screenshots.cpp
                   ${CMAKE_SOURCE_DIR}/ui/src/theme.cpp ${CMAKE_SOURCE_DIR}/ui/src/mono_icon.cpp
                   ${CMAKE_SOURCE_DIR}/ui/resources/resources.qrc)
    set_target_properties(stud_drawing_test PROPERTIES AUTORCC ON)
    target_include_directories(stud_drawing_test PRIVATE ${CMAKE_SOURCE_DIR}/ui/src)
    target_link_libraries(stud_drawing_test PRIVATE stud_ui_mac_client Qt6::Widgets)
    add_test(NAME drawing_test COMMAND stud_drawing_test)
    set_tests_properties(drawing_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # Shared themes: what one may link to and change, and wearing one.
    add_executable(stud_theme_store_test theme_store_test.cpp ${CMAKE_SOURCE_DIR}/ui/src/theme_store.cpp
                   ${CMAKE_SOURCE_DIR}/ui/src/github_mirror.cpp)
    target_include_directories(stud_theme_store_test PRIVATE ${CMAKE_SOURCE_DIR}/ui/src)
    target_compile_definitions(stud_theme_store_test PRIVATE STUD_VERSION="${STUD_VERSION}")
    target_link_libraries(stud_theme_store_test PRIVATE stud_ui_mac_client Qt6::Gui Qt6::Network)
    add_test(NAME theme_store_test COMMAND stud_theme_store_test)

    # Which launch arguments are Roblox links.
    add_executable(stud_launch_uri_test launch_uri_test.cpp)
    target_link_libraries(stud_launch_uri_test PRIVATE stud_ui_launch_uri)
    add_test(NAME launch_uri_test COMMAND stud_launch_uri_test)

    add_executable(stud_login_encoding_test login_encoding_test.cpp)
    target_include_directories(stud_login_encoding_test PRIVATE ${CMAKE_SOURCE_DIR}/ui/src)
    target_link_libraries(stud_login_encoding_test PRIVATE Qt6::Core)
    add_test(NAME login_encoding_test COMMAND stud_login_encoding_test)

    # A folder opened in cpak goes through its xdg-open as a plain path; elsewhere
    # the desktop's handler gets it.
    add_executable(stud_open_location_test open_location_test.cpp)
    target_link_libraries(stud_open_location_test PRIVATE stud_ui_open_location)
    add_test(NAME open_location_test COMMAND stud_open_location_test)
    set_tests_properties(open_location_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The hand-written gzipped tar, checked against the format and a real tar.
    add_executable(stud_log_archive_test log_archive_test.cpp)
    target_link_libraries(stud_log_archive_test PRIVATE stud_ui_log_archive)
    add_test(NAME log_archive_test COMMAND stud_log_archive_test)


    # jsDelivr's address for a GitHub file.
    add_executable(stud_github_mirror_test github_mirror_test.cpp)
    target_link_libraries(stud_github_mirror_test PRIVATE stud_ui_mac_client)
    add_test(NAME github_mirror_test COMMAND stud_github_mirror_test)

    add_executable(stud_prepare_shaders_test prepare_shaders_test.cpp)
    target_link_libraries(stud_prepare_shaders_test PRIVATE stud_ui_mac_client)
    add_test(NAME prepare_shaders_test COMMAND stud_prepare_shaders_test)

    # Frame generation: picking MAKO's and OpenFG's releases out of GitHub's list, and version order.
    add_executable(stud_frame_generation_test frame_generation_test.cpp)
    target_link_libraries(stud_frame_generation_test PRIVATE stud_ui_mac_client)
    add_test(NAME frame_generation_test COMMAND stud_frame_generation_test)

    # Roblox's settings file: one element changed, the rest untouched.
    add_executable(stud_roblox_settings_test roblox_settings_test.cpp)
    target_link_libraries(stud_roblox_settings_test PRIVATE stud_ui_mac_client)
    add_test(NAME roblox_settings_test COMMAND stud_roblox_settings_test)

    # The assigned channel read, and Roblox's own installer's leftovers removed.
    add_executable(stud_release_channel_test release_channel_test.cpp)
    target_link_libraries(stud_release_channel_test PRIVATE stud_ui_mac_client)
    add_test(NAME release_channel_test COMMAND stud_release_channel_test)

    # The Flatpak permission check: overrides and revocations honoured.
    add_executable(stud_flatpak_permissions_test flatpak_permissions_test.cpp)
    target_link_libraries(stud_flatpak_permissions_test PRIVATE stud_ui_mac_client)
    add_test(NAME flatpak_permissions_test COMMAND stud_flatpak_permissions_test)

    # Discord presence: a socket that hangs up doesn't hide a working one.
    add_executable(stud_discord_rpc_test discord_rpc_test.cpp ../ui/src/discord_rpc.cpp)
    target_link_libraries(stud_discord_rpc_test PRIVATE stud_ui_mac_client)
    add_test(NAME discord_rpc_test COMMAND stud_discord_rpc_test)

    # The client's code manifest: changed code noticed, FFlags and
    # customizations ignored.
    add_executable(stud_client_integrity_test client_integrity_test.cpp)
    target_link_libraries(stud_client_integrity_test PRIVATE stud_ui_mac_client)
    add_test(NAME client_integrity_test COMMAND stud_client_integrity_test)

    # Roblox's code signature: the installed client passes, tampering fails. Skips without a client.
    add_executable(stud_code_signature_test code_signature_test.cpp)
    target_link_libraries(stud_code_signature_test PRIVATE stud_ui_mac_client)
    add_test(NAME code_signature_test COMMAND stud_code_signature_test)
    set_tests_properties(code_signature_test PROPERTIES SKIP_RETURN_CODE 77)

    # Unpacking the client: symbolic links, and nothing outside the folder.
    add_executable(stud_zip_extract_test zip_extract_test.cpp)
    target_link_libraries(stud_zip_extract_test PRIVATE stud_ui_mac_client)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/zip_scratch)
    add_test(NAME zip_extract_test COMMAND stud_zip_extract_test
             ${CMAKE_CURRENT_BINARY_DIR}/zip_scratch)

    # FastFlag presets and the allowlist.
    add_executable(stud_fflags_test fflags_test.cpp)
    target_link_libraries(stud_fflags_test PRIVATE stud_ui_mac_client)
    add_test(NAME fflags_test COMMAND stud_fflags_test)

    # Customizations over a client build, and the build put back as it came.
    add_executable(stud_customization_test customization_test.cpp)
    target_link_libraries(stud_customization_test PRIVATE stud_ui_mac_client)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/customization_scratch)
    add_test(NAME customization_test COMMAND stud_customization_test ${CMAKE_CURRENT_BINARY_DIR}/customization_scratch)
endif()

# Settings storage.
add_executable(stud_settings_test settings_test.cpp)
target_link_libraries(stud_settings_test PRIVATE stud_config)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/settings_scratch)
add_test(NAME settings_test COMMAND stud_settings_test
         ${CMAKE_CURRENT_BINARY_DIR}/settings_scratch)

# Every STUD_* variable the source reads is documented in docs/environment.md.
add_executable(stud_env_documented_test env_documented_test.cpp)
add_test(NAME env_documented_test
         COMMAND stud_env_documented_test "${CMAKE_SOURCE_DIR}")

# The release workflow's release notes: the SUMMARY section only, no HTML.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME release_summary_test
             COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/release_summary_test.py"
                     "${CMAKE_SOURCE_DIR}")
endif()

# What of the client's output may reach the session log.
add_executable(stud_log_scrub_test log_scrub_test.cpp)
target_link_libraries(stud_log_scrub_test PRIVATE stud_ui_log_archive)
add_test(NAME log_scrub_test COMMAND stud_log_scrub_test)
