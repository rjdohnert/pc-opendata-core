cmake_minimum_required(VERSION 3.16)
project(pc-opendata-core VERSION 27.04 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(GNUInstallDirs)
include(CTest)

# Core library sources
set(OPENDATA_CORE_SOURCES
    src/core/util.c
    src/json/json.c
    src/search/fts.c
    src/search/rtree.c
    src/extensions/extensions.c
    src/storage/storage.c
    src/sql/sql.c
)

# Static library
add_library(opendata STATIC ${OPENDATA_CORE_SOURCES})
add_library(opendata::opendata ALIAS opendata)

target_include_directories(opendata
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(opendata PRIVATE -Wall -Wextra -Wpedantic -Werror)
    if(NOT WIN32)
        target_link_libraries(opendata PUBLIC pthread ${CMAKE_DL_LIBS})
    endif()
endif()

# Standalone CLI Executable
add_executable(opendatacore
    src/cli/shell.c
    src/tests/selftest.c
    src/cli/main.c
)
target_include_directories(opendatacore PRIVATE include src/core)
target_link_libraries(opendatacore PRIVATE opendata)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(opendatacore PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# Amalgamated executable if available
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/amalgamation/opendatacore.c")
    add_executable(opendatacore-amalgamated amalgamation/opendatacore.c)
    target_include_directories(opendatacore-amalgamated PRIVATE include)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(opendatacore-amalgamated PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(NOT WIN32)
            target_link_libraries(opendatacore-amalgamated PRIVATE pthread ${CMAKE_DL_LIBS})
        endif()
    endif()
endif()

# Test Suite
if(BUILD_TESTING)
    set(TEST_PROGRAMS abi_test fault_test format_recovery_test concurrency_test)
    foreach(test_name ${TEST_PROGRAMS})
        string(REPLACE "_" "-" bin_name ${test_name})
        add_executable(${bin_name} src/tests/${test_name}.c)
        target_include_directories(${bin_name} PRIVATE include src/core)
        target_link_libraries(${bin_name} PRIVATE opendata)
        if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${bin_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
        add_test(NAME ${bin_name} COMMAND ${bin_name})
    endforeach()
    add_test(NAME opendatacore_self_test COMMAND opendatacore --self-test)
    add_test(NAME opendatacore_stress_test COMMAND opendatacore --stress-test)
endif()

# Installation rules
install(TARGETS opendata opendatacore
    EXPORT opendataTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
