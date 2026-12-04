cmake_minimum_required(VERSION 3.20)
project(linux_communication_app LANGUAGES CXX)

find_package(Threads REQUIRED)
find_path(LIBURING_INCLUDE_DIR liburing.h REQUIRED)
find_library(LIBURING_LIBRARY uring REQUIRED)
find_path(OPUS_INCLUDE_DIR opus/opus.h REQUIRED)
find_library(OPUS_LIBRARY opus REQUIRED)
find_package(JPEG REQUIRED)
include(CTest)
option(ENABLE_PHASE4_CONTAINER_TEST
    "Register the Phase 4 test that requires an externally running container"
    OFF
)
option(ENABLE_LIVE_AUDIO_DEMO
    "Build the manual ALSA microphone-to-speaker loopback demo"
    OFF
)
option(ENABLE_LIVE_AUDIO_CLIENT
    "Build communication_client with ALSA microphone and speaker support"
    OFF
)
option(ENABLE_WAYLAND_SCREEN_CAPTURE
    "Build the Wayland XDG Portal/PipeWire screen-capture session"
    OFF
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/common/include)

# Opt-in hardware-free peer; built explicitly for the virtual-network demo.
option(ENABLE_NETWORK_TEST_PEER "Build the separate-IP synthetic voice peer" OFF)
if(ENABLE_NETWORK_TEST_PEER)
add_executable(phase5_network_peer EXCLUDE_FROM_ALL
    tests/manual/phase5_network_peer.cpp
    client/src/text_client.cpp
    common/src/audio_codec.cpp
    common/src/audio_packet.cpp
    common/src/audio_stream_mixer.cpp
)
target_include_directories(phase5_network_peer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client/include
    ${OPUS_INCLUDE_DIR}
)
target_link_libraries(phase5_network_peer PRIVATE ${OPUS_LIBRARY})
endif()

add_library(room_registry STATIC server/src/room_manager.cpp)

add_library(audio_transport STATIC
    common/src/audio_packet.cpp
    common/src/audio_session.cpp
    common/src/audio_udp_transport.cpp
)

add_library(video_protocol STATIC
    common/src/video_frame.cpp
)

add_library(screen_frame_encoder STATIC
    common/src/screen_frame_encoder.cpp
    common/src/mjpeg_frame.cpp
)
target_include_directories(screen_frame_encoder PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/common/include
)
target_link_libraries(screen_frame_encoder PUBLIC JPEG::JPEG)

add_library(server_application STATIC server/src/application/server_application.cpp
    server/src/chat_protocol.cpp)
target_include_directories(server_application PUBLIC server/src)
target_link_libraries(server_application PUBLIC room_registry)

add_library(server_runtime STATIC server/src/application/server_runtime.cpp
    server/src/media/media_service.cpp)
target_include_directories(server_runtime PUBLIC server/src)
target_link_libraries(server_runtime PUBLIC server_application audio_transport Threads::Threads)

add_executable(communication_server
    server/src/main.cpp
    server/src/tcp_server.cpp
    server/src/chat_protocol.cpp
    common/src/video_udp_transport.cpp
    common/src/video_frame.cpp
)
add_executable(communication_client
    client/src/main.cpp
    client/src/application/client_application.cpp
    client/src/ui/cli/arguments.cpp
    client/src/ui/cli/commands.cpp
    client/src/ui/cli/terminal_ui.cpp
    client/src/text_client.cpp
    client/src/video_client.cpp
    client/src/video_capture_device.cpp
    common/src/video_frame.cpp
    common/src/mjpeg_frame.cpp
)

if(ENABLE_WAYLAND_SCREEN_CAPTURE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WAYLAND_CAPTURE REQUIRED IMPORTED_TARGET
        libportal libpipewire-0.3
    )
    add_library(wayland_screen_capture STATIC
        client/src/wayland_portal_capture.cpp
    )
    target_include_directories(wayland_screen_capture PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
    )
    target_link_libraries(wayland_screen_capture PUBLIC
        PkgConfig::WAYLAND_CAPTURE
    )
    add_executable(phase7_portal_capture_smoke
        tests/manual/phase7_portal_capture_smoke.cpp
    )
    target_include_directories(phase7_portal_capture_smoke PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
    )
    target_link_libraries(phase7_portal_capture_smoke PRIVATE
        wayland_screen_capture
        screen_frame_encoder
    )
    target_sources(communication_client PRIVATE
        client/src/screen_video_client.cpp
    )
    target_compile_definitions(communication_client PRIVATE
        ENABLE_WAYLAND_SCREEN_CAPTURE
    )
    target_link_libraries(communication_client PRIVATE
        wayland_screen_capture
        screen_frame_encoder
        video_protocol
    )
endif()

add_executable(phase6_video_capture_smoke
    tests/manual/phase6_video_capture_smoke.cpp
    client/src/video_capture_device.cpp
    common/src/mjpeg_frame.cpp
    common/src/video_frame.cpp
)
target_include_directories(phase6_video_capture_smoke PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client/include
    ${CMAKE_CURRENT_SOURCE_DIR}/common/include
)

add_executable(phase6_video_receive_smoke
    tests/manual/phase6_video_receive_smoke.cpp
    client/src/text_client.cpp
    common/src/video_frame.cpp
)
target_include_directories(phase6_video_receive_smoke PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client/include
    ${CMAKE_CURRENT_SOURCE_DIR}/common/include
)
if(ENABLE_LIVE_AUDIO_CLIENT)
    find_package(ALSA REQUIRED)
    target_sources(communication_client PRIVATE
        client/src/voice_client.cpp
        client/src/voice_packet_receiver.cpp
        client/src/audio_playback_streams.cpp
        client/src/audio_client_session.cpp
        common/src/audio_codec.cpp
        common/src/audio_jitter_buffer.cpp
        common/src/audio_stream_mixer.cpp
    )
    target_include_directories(communication_client PRIVATE
        ${ALSA_INCLUDE_DIRS}
        ${OPUS_INCLUDE_DIR}
    )
    target_compile_definitions(communication_client PRIVATE ENABLE_LIVE_AUDIO_CLIENT)
    target_link_libraries(communication_client PRIVATE
        audio_transport
        ${ALSA_LIBRARIES}
        ${OPUS_LIBRARY}
    )
endif()

target_include_directories(communication_server PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    ${LIBURING_INCLUDE_DIR}
)
target_include_directories(communication_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client/include
)
target_link_libraries(communication_server PRIVATE
    Threads::Threads
    ${LIBURING_LIBRARY}
    room_registry
    audio_transport
)

if(BUILD_TESTING)
    add_executable(client_cli_test tests/unit/client_cli_test.cpp
        client/src/ui/cli/arguments.cpp client/src/ui/cli/commands.cpp)
    target_include_directories(client_cli_test PRIVATE client/include)
    add_test(NAME client_cli_test COMMAND client_cli_test)
    set_tests_properties(client_cli_test PROPERTIES LABELS "architecture;unit")

    add_executable(server_application_test tests/unit/server_application_test.cpp)
    target_link_libraries(server_application_test PRIVATE server_application)
    add_test(NAME server_application_test COMMAND server_application_test)
    set_tests_properties(server_application_test PROPERTIES LABELS "architecture;unit")

    add_executable(phase5_voice_source_test tests/integration/phase5_voice_source_test.cpp
        client/src/voice_packet_receiver.cpp common/src/audio_packet.cpp)
    target_include_directories(phase5_voice_source_test PRIVATE client/include server/src)
    foreach(scenario port address oversized identity)
        add_test(NAME phase5_voice_source_${scenario}_test COMMAND phase5_voice_source_test ${scenario})
        set_tests_properties(phase5_voice_source_${scenario}_test PROPERTIES LABELS "phase5;integration")
    endforeach()
    add_executable(phase5_audio_playback_test tests/unit/phase5_audio_playback_test.cpp
        client/src/audio_playback_streams.cpp common/src/audio_codec.cpp
        common/src/audio_jitter_buffer.cpp common/src/audio_stream_mixer.cpp)
    target_include_directories(phase5_audio_playback_test PRIVATE client/include ${OPUS_INCLUDE_DIR})
    target_link_libraries(phase5_audio_playback_test PRIVATE ${OPUS_LIBRARY})
    foreach(scenario isolation expiry capacity)
        add_test(NAME phase5_audio_playback_${scenario}_test COMMAND phase5_audio_playback_test ${scenario})
        set_tests_properties(phase5_audio_playback_${scenario}_test PROPERTIES LABELS "phase5;unit")
    endforeach()
    add_executable(phase8_video_restart_test tests/integration/phase8_video_restart_test.cpp
        common/src/video_udp_transport.cpp common/src/video_frame.cpp)
    target_include_directories(phase8_video_restart_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/server/src)
    foreach(scenario revoke endpoint close repeat)
        add_test(NAME phase8_video_restart_${scenario}_test COMMAND phase8_video_restart_test ${scenario})
        set_tests_properties(phase8_video_restart_${scenario}_test PROPERTIES LABELS "phase8;integration")
    endforeach()
    add_executable(phase8_viewer_room_test tests/integration/phase8_viewer_room_test.cpp)
    target_include_directories(phase8_viewer_room_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include ${CMAKE_CURRENT_SOURCE_DIR}/server/src)
    target_link_libraries(phase8_viewer_room_test PRIVATE Threads::Threads)
    add_dependencies(phase8_viewer_room_test phase6_video_receive_smoke)
    add_test(NAME phase8_viewer_room_test
        COMMAND phase8_viewer_room_test $<TARGET_FILE:phase6_video_receive_smoke>)
    set_tests_properties(phase8_viewer_room_test PROPERTIES LABELS "phase8;integration")
    add_executable(phase8_client_registration_test
        tests/integration/phase8_client_registration_test.cpp client/src/text_client.cpp)
    target_include_directories(phase8_client_registration_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include ${CMAKE_CURRENT_SOURCE_DIR}/server/src)
    target_link_libraries(phase8_client_registration_test PRIVATE Threads::Threads)
    add_test(NAME phase8_client_registration_test COMMAND phase8_client_registration_test)
    add_test(NAME phase8_client_registration_invalid_test COMMAND phase8_client_registration_test invalid)
    add_test(NAME phase8_client_registration_deadline_test COMMAND phase8_client_registration_test deadline)
    set_tests_properties(phase8_client_registration_test phase8_client_registration_invalid_test
        phase8_client_registration_deadline_test PROPERTIES LABELS "phase8;integration")
    add_executable(phase8_client_stream_test
        tests/integration/phase8_client_stream_test.cpp client/src/text_client.cpp)
    target_include_directories(phase8_client_stream_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include ${CMAKE_CURRENT_SOURCE_DIR}/server/src)
    target_link_libraries(phase8_client_stream_test PRIVATE Threads::Threads)
    add_test(NAME phase8_client_stream_test COMMAND phase8_client_stream_test)
    add_test(NAME phase8_client_deadline_test COMMAND phase8_client_stream_test deadline)
    set_tests_properties(phase8_client_stream_test phase8_client_deadline_test
        PROPERTIES LABELS "phase8;integration")
    add_executable(phase8_room_events_test
        tests/integration/phase8_room_events_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp)
    target_include_directories(phase8_room_events_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src ${LIBURING_INCLUDE_DIR})
    target_link_libraries(phase8_room_events_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry)
    add_test(NAME phase8_room_events_test COMMAND phase8_room_events_test)
    set_tests_properties(phase8_room_events_test PROPERTIES LABELS "phase8;integration")
    add_executable(phase8_five_client_test
        tests/integration/phase8_five_client_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase8_five_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase8_five_client_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry)
    add_test(NAME phase8_five_client_test COMMAND phase8_five_client_test)
    set_tests_properties(phase8_five_client_test PROPERTIES LABELS "phase8;integration")
    add_executable(phase8_voice_switch_test tests/integration/phase8_voice_switch_test.cpp)
    target_include_directories(phase8_voice_switch_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/server/src)
    if(ENABLE_LIVE_AUDIO_CLIENT)
        add_dependencies(phase8_voice_switch_test communication_client)
        add_test(NAME phase8_voice_switch_test
            COMMAND phase8_voice_switch_test $<TARGET_FILE:communication_client>)
        set_tests_properties(phase8_voice_switch_test PROPERTIES LABELS "phase8;integration")
    endif()
    add_executable(phase8_room_startup_test
        tests/integration/phase8_room_startup_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase8_room_startup_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase8_room_startup_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry
    )
    add_dependencies(phase8_room_startup_test communication_client)
    add_test(NAME phase8_room_startup_test
        COMMAND phase8_room_startup_test $<TARGET_FILE:communication_client>)
    set_tests_properties(phase8_room_startup_test PROPERTIES LABELS "phase8;integration")

    add_executable(phase8_room_media_test
        tests/integration/phase8_room_media_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase8_room_media_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase8_room_media_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry
    )
    add_test(NAME phase8_room_media_test COMMAND phase8_room_media_test)
    set_tests_properties(phase8_room_media_test PROPERTIES LABELS "phase8;integration")

    add_executable(phase8_room_client_test
        tests/integration/phase8_room_client_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase8_room_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase8_room_client_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry
    )
    add_test(NAME phase8_room_client_test COMMAND phase8_room_client_test)
    set_tests_properties(phase8_room_client_test PROPERTIES LABELS "phase8;integration")

    add_executable(phase8_room_protocol_test tests/unit/phase8_room_protocol_test.cpp)
    add_test(NAME phase8_room_protocol_test COMMAND phase8_room_protocol_test)
    set_tests_properties(phase8_room_protocol_test PROPERTIES LABELS "phase8;unit")

    add_executable(phase8_room_commands_test
        tests/integration/phase8_room_commands_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase8_room_commands_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase8_room_commands_test PRIVATE
        Threads::Threads ${LIBURING_LIBRARY} audio_transport room_registry
    )
    add_test(NAME phase8_room_commands_test COMMAND phase8_room_commands_test)
    set_tests_properties(phase8_room_commands_test PROPERTIES LABELS "phase8;integration")

    add_executable(phase8_room_membership_test
        tests/unit/phase8_room_membership_test.cpp
        server/src/room_manager.cpp
    )
    target_include_directories(phase8_room_membership_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase8_room_membership_test COMMAND phase8_room_membership_test)
    set_tests_properties(phase8_room_membership_test PROPERTIES LABELS "phase8;unit")

    add_executable(phase8_room_manager_test
        tests/unit/phase8_room_manager_test.cpp
        server/src/room_manager.cpp
    )
    target_include_directories(phase8_room_manager_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase8_room_manager_test COMMAND phase8_room_manager_test)
    set_tests_properties(phase8_room_manager_test PROPERTIES LABELS "phase8;unit")

    add_executable(phase1_connection_test
        tests/integration/phase1_connection_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase1_connection_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase1_connection_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase1_connection_test COMMAND phase1_connection_test)
    set_tests_properties(phase1_connection_test PROPERTIES LABELS "phase1;integration")

    add_executable(phase2_io_uring_test
        tests/integration/phase2_io_uring_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase2_io_uring_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase2_io_uring_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase2_io_uring_test COMMAND phase2_io_uring_test)
    target_link_options(phase2_io_uring_test PRIVATE "-Wl,--wrap=io_uring_wait_cqe_timeout")
    add_test(NAME phase2_interrupted_wait_test COMMAND phase2_io_uring_test interrupted)
    set_tests_properties(phase2_interrupted_wait_test PROPERTIES LABELS "phase2;integration")
    set_tests_properties(phase2_io_uring_test PROPERTIES LABELS "phase2;integration")

    add_executable(phase3_chat_frame_test
        tests/unit/phase3_chat_frame_test.cpp
        server/src/chat_protocol.cpp
    )
    target_include_directories(phase3_chat_frame_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase3_chat_frame_test COMMAND phase3_chat_frame_test)
    set_tests_properties(phase3_chat_frame_test PROPERTIES LABELS "phase3;unit")

    add_executable(phase3_display_name_test
        tests/unit/phase3_display_name_test.cpp
        server/src/chat_protocol.cpp
    )
    target_include_directories(phase3_display_name_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase3_display_name_test COMMAND phase3_display_name_test)
    set_tests_properties(phase3_display_name_test PROPERTIES LABELS "phase3;unit")

    add_executable(phase5_audio_packet_test
        tests/unit/phase5_audio_packet_test.cpp
        common/src/audio_packet.cpp
    )
    target_include_directories(phase5_audio_packet_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase5_audio_packet_test COMMAND phase5_audio_packet_test)
    set_tests_properties(phase5_audio_packet_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase5_audio_session_test
        tests/unit/phase5_audio_session_test.cpp
        common/src/audio_session.cpp
    )
    target_include_directories(phase5_audio_session_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase5_audio_session_test COMMAND phase5_audio_session_test)
    set_tests_properties(phase5_audio_session_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase5_multi_stream_mixer_test
        tests/unit/phase5_multi_stream_mixer_test.cpp
        common/src/audio_stream_mixer.cpp
    )
    target_include_directories(phase5_multi_stream_mixer_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${OPUS_INCLUDE_DIR}
    )
    add_test(NAME phase5_multi_stream_mixer_test COMMAND phase5_multi_stream_mixer_test)
    set_tests_properties(phase5_multi_stream_mixer_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase5_audio_resilience_test
        tests/unit/phase5_audio_resilience_test.cpp
        common/src/audio_jitter_buffer.cpp
        common/src/audio_stream_mixer.cpp
    )
    target_include_directories(phase5_audio_resilience_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${OPUS_INCLUDE_DIR}
    )
    add_test(NAME phase5_audio_resilience_test COMMAND phase5_audio_resilience_test)
    set_tests_properties(phase5_audio_resilience_test PROPERTIES LABELS "phase5;unit")
    foreach(scenario capacity gap duplicate)
        add_test(NAME phase5_audio_jitter_${scenario}_test COMMAND phase5_audio_resilience_test ${scenario})
        set_tests_properties(phase5_audio_jitter_${scenario}_test PROPERTIES LABELS "phase5;unit")
    endforeach()

    add_executable(phase5_audio_client_session_test
        tests/unit/phase5_audio_client_session_test.cpp
        client/src/audio_client_session.cpp
        common/src/audio_packet.cpp
    )
    target_include_directories(phase5_audio_client_session_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase5_audio_client_session_test COMMAND phase5_audio_client_session_test)
    set_tests_properties(phase5_audio_client_session_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase5_voice_registration_test
        tests/unit/phase5_voice_registration_test.cpp
        server/src/chat_protocol.cpp
    )
    target_include_directories(phase5_voice_registration_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase5_voice_registration_test COMMAND phase5_voice_registration_test)
    set_tests_properties(phase5_voice_registration_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase5_voice_registration_integration_test
        tests/integration/phase5_voice_registration_integration_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase5_voice_registration_integration_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase5_voice_registration_integration_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase5_voice_registration_integration_test
        COMMAND phase5_voice_registration_integration_test)
    set_tests_properties(phase5_voice_registration_integration_test PROPERTIES
        LABELS "phase5;integration")

    add_executable(phase5_unified_text_client_test
        tests/integration/phase5_unified_text_client_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase5_unified_text_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase5_unified_text_client_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase5_unified_text_client_test COMMAND phase5_unified_text_client_test)
    set_tests_properties(phase5_unified_text_client_test PROPERTIES LABELS "phase5;integration")

    add_executable(phase5_udp_transport_test
        tests/integration/phase5_udp_transport_test.cpp
        common/src/audio_packet.cpp
        common/src/audio_session.cpp
        common/src/audio_udp_transport.cpp
    )
    target_include_directories(phase5_udp_transport_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase5_udp_transport_test COMMAND phase5_udp_transport_test)
    set_tests_properties(phase5_udp_transport_test PROPERTIES LABELS "phase5;integration")
    foreach(scenario authorization endpoints)
        add_test(NAME phase5_audio_restart_${scenario}_test COMMAND phase5_udp_transport_test ${scenario})
        set_tests_properties(phase5_audio_restart_${scenario}_test PROPERTIES LABELS "phase5;integration")
    endforeach()

    add_executable(phase5_voice_e2e_test
        tests/integration/phase5_voice_e2e_test.cpp
        common/src/audio_packet.cpp
        common/src/audio_session.cpp
        common/src/audio_udp_transport.cpp
        common/src/audio_stream_mixer.cpp
        common/src/audio_codec.cpp
    )
    target_include_directories(phase5_voice_e2e_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${OPUS_INCLUDE_DIR}
    )
    target_link_libraries(phase5_voice_e2e_test PRIVATE ${OPUS_LIBRARY})
    add_test(NAME phase5_voice_e2e_test COMMAND phase5_voice_e2e_test)
    set_tests_properties(phase5_voice_e2e_test PROPERTIES LABELS "phase5;integration")

    add_executable(phase5_opus_codec_test
        tests/unit/phase5_opus_codec_test.cpp
        common/src/audio_codec.cpp
    )
    target_include_directories(phase5_opus_codec_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${OPUS_INCLUDE_DIR}
    )
    target_link_libraries(phase5_opus_codec_test PRIVATE ${OPUS_LIBRARY})
    add_test(NAME phase5_opus_codec_test COMMAND phase5_opus_codec_test)
    set_tests_properties(phase5_opus_codec_test PROPERTIES LABELS "phase5;unit")

    add_executable(phase6_video_frame_test
        tests/unit/phase6_video_frame_test.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase6_video_frame_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase6_video_frame_test COMMAND phase6_video_frame_test)
    set_tests_properties(phase6_video_frame_test PROPERTIES LABELS "phase6;unit")

    add_executable(phase6_video_capture_test
        tests/unit/phase6_video_capture_test.cpp
        client/src/video_capture_device.cpp
        common/src/mjpeg_frame.cpp
    )
    target_include_directories(phase6_video_capture_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase6_video_capture_test COMMAND phase6_video_capture_test)
    set_tests_properties(phase6_video_capture_test PROPERTIES LABELS "phase6;unit")

    add_executable(phase6_video_udp_transport_test
        tests/integration/phase6_video_udp_transport_test.cpp
        common/src/video_frame.cpp
        common/src/video_udp_transport.cpp
    )
    target_include_directories(phase6_video_udp_transport_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase6_video_udp_transport_test
        COMMAND phase6_video_udp_transport_test)
    set_tests_properties(phase6_video_udp_transport_test PROPERTIES
        LABELS "phase6;integration")

    add_executable(phase6_video_registration_integration_test
        tests/integration/phase6_video_registration_integration_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase6_video_registration_integration_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase6_video_registration_integration_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase6_video_registration_integration_test
        COMMAND phase6_video_registration_integration_test)
    set_tests_properties(phase6_video_registration_integration_test PROPERTIES
        LABELS "phase6;integration")

    add_executable(phase7_screen_share_integration_test
        tests/integration/phase7_screen_share_integration_test.cpp
        client/src/text_client.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase7_screen_share_integration_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase7_screen_share_integration_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
        screen_frame_encoder
    )
    add_test(NAME phase7_screen_share_integration_test
        COMMAND phase7_screen_share_integration_test)
    set_tests_properties(phase7_screen_share_integration_test PROPERTIES
        LABELS "phase7;integration")

    add_executable(phase6_video_control_test
        tests/unit/phase6_video_control_test.cpp
        server/src/chat_protocol.cpp
    )
    target_include_directories(phase6_video_control_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
    )
    add_test(NAME phase6_video_control_test COMMAND phase6_video_control_test)
    set_tests_properties(phase6_video_control_test PROPERTIES LABELS "phase6;unit")

    add_executable(phase6_video_client_test
        tests/unit/phase6_video_client_test.cpp
        client/src/video_client.cpp
        client/src/video_capture_device.cpp
        common/src/video_frame.cpp
        common/src/mjpeg_frame.cpp
    )
    target_include_directories(phase6_video_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase6_video_client_test COMMAND phase6_video_client_test)
    set_tests_properties(phase6_video_client_test PROPERTIES LABELS "phase6;unit")

    add_executable(phase6_mjpeg_frame_test
        tests/unit/phase6_mjpeg_frame_test.cpp
        common/src/mjpeg_frame.cpp
    )
    target_include_directories(phase6_mjpeg_frame_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase6_mjpeg_frame_test COMMAND phase6_mjpeg_frame_test)
    set_tests_properties(phase6_mjpeg_frame_test PROPERTIES LABELS "phase6;unit")

    add_executable(phase7_screen_capture_contract_test
        tests/unit/phase7_screen_capture_contract_test.cpp
    )
    target_include_directories(phase7_screen_capture_contract_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase7_screen_capture_contract_test
        COMMAND phase7_screen_capture_contract_test)
    set_tests_properties(phase7_screen_capture_contract_test PROPERTIES
        LABELS "phase7;unit")

    add_executable(phase7_screen_frame_encoder_test
        tests/unit/phase7_screen_frame_encoder_test.cpp
    )
    target_include_directories(phase7_screen_frame_encoder_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    target_link_libraries(phase7_screen_frame_encoder_test PRIVATE
        screen_frame_encoder
    )
    add_test(NAME phase7_screen_frame_encoder_test
        COMMAND phase7_screen_frame_encoder_test)
    set_tests_properties(phase7_screen_frame_encoder_test PROPERTIES
        LABELS "phase7;unit")

    add_executable(phase7_video_fragmentation_test
        tests/unit/phase7_video_fragmentation_test.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase7_video_fragmentation_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
    )
    add_test(NAME phase7_video_fragmentation_test
        COMMAND phase7_video_fragmentation_test)
    foreach(scenario global sender count length)
        add_test(NAME phase7_video_limits_${scenario}_test COMMAND phase7_video_fragmentation_test ${scenario})
        set_tests_properties(phase7_video_limits_${scenario}_test PROPERTIES LABELS "phase7;unit")
    endforeach()
    foreach(scenario duplicate progress quota)
        add_test(NAME phase7_video_expiry_${scenario}_test COMMAND phase7_video_fragmentation_test expiry_${scenario})
        set_tests_properties(phase7_video_expiry_${scenario}_test PROPERTIES LABELS "phase7;unit")
    endforeach()
    set_tests_properties(phase7_video_fragmentation_test PROPERTIES
        LABELS "phase7;unit")

    if(ENABLE_WAYLAND_SCREEN_CAPTURE)
        add_executable(phase7_screen_video_client_test
            tests/unit/phase7_screen_video_client_test.cpp
            client/src/screen_video_client.cpp
        )
        target_include_directories(phase7_screen_video_client_test PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/client/include
        )
        target_link_libraries(phase7_screen_video_client_test PRIVATE
            wayland_screen_capture
            screen_frame_encoder
            video_protocol
        )
        add_test(NAME phase7_screen_video_client_test
            COMMAND phase7_screen_video_client_test)
        set_tests_properties(phase7_screen_video_client_test PROPERTIES
            LABELS "phase7;unit")
    endif()


    add_executable(phase3_handshake_test
        tests/integration/phase3_handshake_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase3_handshake_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase3_handshake_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase3_handshake_test COMMAND phase3_handshake_test)
    set_tests_properties(phase3_handshake_test PROPERTIES LABELS "phase3;integration")

    add_executable(phase3_message_relay_test
        tests/integration/phase3_message_relay_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase3_message_relay_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase3_message_relay_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase3_message_relay_test COMMAND phase3_message_relay_test)
    set_tests_properties(phase3_message_relay_test PROPERTIES LABELS "phase3;integration")

    add_executable(phase3_order_disconnect_test
        tests/integration/phase3_order_disconnect_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase3_order_disconnect_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase3_order_disconnect_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase3_order_disconnect_test COMMAND phase3_order_disconnect_test)
    set_tests_properties(phase3_order_disconnect_test PROPERTIES LABELS "phase3;integration")

    add_executable(phase3_invalid_input_test
        tests/integration/phase3_invalid_input_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase3_invalid_input_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase3_invalid_input_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase3_invalid_input_test COMMAND phase3_invalid_input_test)
    set_tests_properties(phase3_invalid_input_test PROPERTIES LABELS "phase3;integration")

    add_executable(phase3_slow_client_test
        tests/integration/phase3_slow_client_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase3_slow_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase3_slow_client_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase3_slow_client_test COMMAND phase3_slow_client_test)
    set_tests_properties(phase3_slow_client_test PROPERTIES LABELS "phase3;integration")

    add_executable(phase4_multi_client_test
        tests/integration/phase4_multi_client_test.cpp
        server/src/tcp_server.cpp
        server/src/chat_protocol.cpp
        common/src/video_udp_transport.cpp
        common/src/video_frame.cpp
    )
    target_include_directories(phase4_multi_client_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server/src
        ${LIBURING_INCLUDE_DIR}
    )
    target_link_libraries(phase4_multi_client_test PRIVATE
        Threads::Threads
        ${LIBURING_LIBRARY}
        room_registry
        audio_transport
    )
    add_test(NAME phase4_multi_client_test COMMAND phase4_multi_client_test)
    set_tests_properties(phase4_multi_client_test PROPERTIES LABELS "phase4;integration")

    add_executable(phase4_container_connection_test
        tests/integration/phase4_container_connection_test.cpp
    )
    add_executable(phase4_five_client_test
        tests/integration/phase4_five_client_test.cpp
    )
    if(ENABLE_PHASE4_CONTAINER_TEST)
        add_test(NAME phase4_container_connection_test
            COMMAND phase4_container_connection_test
        )
        set_tests_properties(phase4_container_connection_test PROPERTIES
            LABELS "phase4;integration;container"
            ENVIRONMENT "COMMUNICATION_SERVER_HOST=127.0.0.1;COMMUNICATION_SERVER_PORT=8080"
        )
        add_test(NAME phase4_five_client_test COMMAND phase4_five_client_test)
        set_tests_properties(phase4_five_client_test PROPERTIES
            LABELS "phase4;integration;container"
            ENVIRONMENT "COMMUNICATION_SERVER_HOST=127.0.0.1;COMMUNICATION_SERVER_PORT=8080"
        )
    endif()
    # Bound every automated test, including blocking socket calls and shutdown.
    get_property(communication_tests DIRECTORY PROPERTY TESTS)
    if(communication_tests)
        set_tests_properties(${communication_tests} PROPERTIES TIMEOUT 30)
    endif()
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(communication_server PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(communication_client PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ENABLE_LIVE_AUDIO_DEMO)
    find_package(ALSA REQUIRED)
    add_executable(live_audio_loopback
        client/src/live_audio_loopback.cpp
        common/src/audio_codec.cpp
    )
    target_include_directories(live_audio_loopback PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/common/include
        ${OPUS_INCLUDE_DIR}
        ${ALSA_INCLUDE_DIRS}
    )
    target_link_libraries(live_audio_loopback PRIVATE
        ${OPUS_LIBRARY}
        ${ALSA_LIBRARIES}
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(live_audio_loopback PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()


# Composition dependency for each existing embedded-server executable.
target_link_libraries(communication_server PRIVATE server_runtime)
if(BUILD_TESTING)
    target_link_libraries(phase8_room_events_test PRIVATE server_runtime)
    target_link_libraries(phase8_five_client_test PRIVATE server_runtime)
    target_link_libraries(phase8_room_startup_test PRIVATE server_runtime)
    target_link_libraries(phase8_room_media_test PRIVATE server_runtime)
    target_link_libraries(phase8_room_client_test PRIVATE server_runtime)
    target_link_libraries(phase8_room_commands_test PRIVATE server_runtime)
    target_link_libraries(phase1_connection_test PRIVATE server_runtime)
    target_link_libraries(phase2_io_uring_test PRIVATE server_runtime)
    target_link_libraries(phase5_voice_registration_integration_test PRIVATE server_runtime)
    target_link_libraries(phase5_unified_text_client_test PRIVATE server_runtime)
    target_link_libraries(phase6_video_registration_integration_test PRIVATE server_runtime)
    target_link_libraries(phase7_screen_share_integration_test PRIVATE server_runtime)
    target_link_libraries(phase3_handshake_test PRIVATE server_runtime)
    target_link_libraries(phase3_message_relay_test PRIVATE server_runtime)
    target_link_libraries(phase3_order_disconnect_test PRIVATE server_runtime)
    target_link_libraries(phase3_invalid_input_test PRIVATE server_runtime)
    target_link_libraries(phase3_slow_client_test PRIVATE server_runtime)
    target_link_libraries(phase4_multi_client_test PRIVATE server_runtime)
endif()
