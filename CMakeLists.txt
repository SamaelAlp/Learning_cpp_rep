cmake_minimum_required(VERSION 3.20)
project(chat_learning CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ═══════════════════════════════════════════════════════════════
# Зависимости
# ═══════════════════════════════════════════════════════════════
find_package(GTest REQUIRED)
find_package(Boost REQUIRED)
find_package(Threads REQUIRED)
find_package(lab_kafka REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(RDKAFKA REQUIRED IMPORTED_TARGET rdkafka++)

enable_testing()

# ═══════════════════════════════════════════════════════════════
# Слой domain (ядро) — header-only
# ═══════════════════════════════════════════════════════════════
add_library(chat_domain INTERFACE)
target_include_directories(chat_domain INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)

# ═══════════════════════════════════════════════════════════════
# Слой application
# ═══════════════════════════════════════════════════════════════
add_library(chat_application
    src/application_impl/chat_service.cpp
    src/application_impl/command_registry.cpp
    src/application_impl/lexer.cpp
)
target_include_directories(chat_application PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/application
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)
target_link_libraries(chat_application PUBLIC chat_domain)

# ═══════════════════════════════════════════════════════════════
# Слой protocol (Этап 13)
# ═══════════════════════════════════════════════════════════════
add_library(chat_protocol
    src/protocol_impl/codec.cpp
)
target_include_directories(chat_protocol PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/protocol
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)
target_link_libraries(chat_protocol PUBLIC chat_domain)

# ═══════════════════════════════════════════════════════════════
# Слой infrastructure
# ═══════════════════════════════════════════════════════════════
add_library(chat_infrastructure
    src/infrastructure_impl/std_engine.cpp
    src/infrastructure_impl/hash_engine.cpp
    src/infrastructure_impl/sharded_store.cpp
    src/infrastructure_impl/engine_factory.cpp
    src/infrastructure_impl/thread_pool.cpp
    src/infrastructure_impl/session_reaper.cpp
    src/infrastructure_impl/file_log_sink.cpp
    src/infrastructure_impl/kafka_event_publisher.cpp
    src/infrastructure_impl/message.cpp
)
target_include_directories(chat_infrastructure PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/infrastructure
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
    ${CMAKE_CURRENT_SOURCE_DIR}/src/application
    ${CMAKE_CURRENT_SOURCE_DIR}/src/protocol
)
target_link_libraries(chat_infrastructure PUBLIC
    chat_domain
    chat_application
    chat_protocol
    atomic
    lab_kafka
    PkgConfig::RDKAFKA 
)

# ═══════════════════════════════════════════════════════════════
# Слой client (Этап 14)
# ═══════════════════════════════════════════════════════════════
add_library(chat_client
    src/client_impl/irc_client.cpp
)
target_include_directories(chat_client PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/client
    ${CMAKE_CURRENT_SOURCE_DIR}/src/protocol
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)
target_link_libraries(chat_client PUBLIC
    chat_protocol
    Boost::boost
    Threads::Threads
)

# ═══════════════════════════════════════════════════════════════
# IRC-клиент (исполняемый файл)
# ═══════════════════════════════════════════════════════════════
add_executable(chat_irc_client src/chat_irc_client/main.cpp)
target_link_libraries(chat_irc_client PRIVATE chat_client)

# ═══════════════════════════════════════════════════════════════
# CLI-клиент (старый, без сети)
# ═══════════════════════════════════════════════════════════════
add_executable(chat_cli src/chat_cli/main.cpp)
target_link_libraries(chat_cli PRIVATE
    chat_application
    chat_infrastructure
    chat_protocol
)

# ═══════════════════════════════════════════════════════════════
# Tail-утилита (чтение Kafka)
# ═══════════════════════════════════════════════════════════════
add_executable(chat_tail src/chat_tail/main.cpp)
target_link_libraries(chat_tail PRIVATE
    chat_application
    chat_infrastructure
)

# ═══════════════════════════════════════════════════════════════
# Тесты
# ═══════════════════════════════════════════════════════════════
add_executable(chat_tests
    # Domain
    tests/test_concepts.cpp
    tests/test_message.cpp
    tests/test_message_id.cpp
    tests/test_ring_buffer.cpp
    tests/test_history_iterator.cpp

    # Application
    tests/test_convert.cpp
    tests/test_lexer.cpp
    tests/test_command_registry.cpp
    tests/test_chat_service.cpp

    # Infrastructure
    tests/test_fnv1a.cpp
    tests/test_hash_engine.cpp
    tests/test_chat_store.cpp
    tests/test_deadlock.cpp
    tests/test_invalidation.cpp
    tests/test_dangling.cpp
    tests/test_dangling_range.cpp
    tests/test_ranges.cpp
    tests/test_thread_pool.cpp
    tests/test_sharded_store.cpp
    tests/test_session_reaper.cpp

    # Protocol (Этап 13)
    tests/test_codec.cpp

    # Lock-free (Этап 12)
    tests/test_metrics.cpp
    tests/test_server_config.cpp
    tests/test_lock_free_stack.cpp
    tests/test_aba.cpp
    tests/test_spin_lock.cpp

    # Client (Этап 14)
    tests/test_irc_client.cpp
)
target_link_libraries(chat_tests PRIVATE
    chat_application
    chat_infrastructure
    chat_protocol
    chat_client
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(chat_tests)

# ═══════════════════════════════════════════════════════════════
# Бенчмарки
# ═══════════════════════════════════════════════════════════════
add_executable(bench_scaling benchmarks/bench_scaling.cpp)
target_link_libraries(bench_scaling PRIVATE chat_infrastructure)
target_include_directories(bench_scaling PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/infrastructure
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)

add_executable(bench_lock_free benchmarks/bench_lock_free.cpp)
target_link_libraries(bench_lock_free PRIVATE chat_infrastructure atomic)
target_include_directories(bench_lock_free PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/infrastructure
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)

add_executable(bench_spinlock benchmarks/bench_spinlock.cpp)
target_link_libraries(bench_spinlock PRIVATE chat_infrastructure)
target_include_directories(bench_spinlock PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/infrastructure
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain
)