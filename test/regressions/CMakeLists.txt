cmake_minimum_required(VERSION 3.20)
project(qBittorrentRegressionTests LANGUAGES CXX)

# A small Qt-only harness for the affected methods, without libtorrent.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Test)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

get_filename_component(QBT_SOURCE_DIR "../.." ABSOLUTE)
set(REGRESSION_SOURCE_REF "" CACHE STRING "Optional Git revision to test instead of the working tree")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${QBT_SOURCE_DIR}/src/base/rss/rss_session.cpp"
    "${QBT_SOURCE_DIR}/src/webui/webapplication.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/extract_sources.py"
)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/extract_sources.py"
        "${QBT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${REGRESSION_SOURCE_REF}"
    COMMAND_ERROR_IS_FATAL ANY
)

add_library(regression_support STATIC
    "${QBT_SOURCE_DIR}/src/base/path.cpp"
    "${QBT_SOURCE_DIR}/src/base/utils/fs.cpp"
    "${QBT_SOURCE_DIR}/src/base/exceptions.cpp"
    "${QBT_SOURCE_DIR}/src/base/http/httperror.cpp"
)
target_include_directories(regression_support PUBLIC "${QBT_SOURCE_DIR}/src" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(regression_support PUBLIC Qt6::Core)
if (WIN32)
    target_compile_definitions(regression_support PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

enable_testing()
add_executable(testrssrefreshinterval
    testrssrefreshinterval.cpp
    "${QBT_SOURCE_DIR}/src/base/settingsstorage.h"
)
add_executable(testwebuifilepaths testwebuifilepaths.cpp)
foreach(testTarget testrssrefreshinterval testwebuifilepaths)
    target_link_libraries(${testTarget} PRIVATE regression_support Qt6::Test)
    add_test(NAME ${testTarget} COMMAND ${testTarget} -o -,txt -o "${testTarget}-results.xml,junitxml")
    set_tests_properties(${testTarget} PROPERTIES TIMEOUT 30)
endforeach()
