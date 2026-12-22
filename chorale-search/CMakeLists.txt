cmake_minimum_required(VERSION 3.16)
project(chorale-search CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# A tool uses a fraction of humlib. Without the rest it is a third of its size.
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND UNIX AND NOT APPLE)
    add_compile_options(-ffunction-sections -fdata-sections)
    add_link_options(-Wl,--gc-sections)
endif()

# With ccache a source is compiled again if its content changed, not just its date.
find_program(CCACHE ccache)
if(CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE}")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/humlib/humlib.h")
    message(FATAL_ERROR "external/humlib is missing. Run: ./scripts/fetch-deps.sh")
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/json/single_include/nlohmann/json.hpp")
    message(FATAL_ERROR "external/json is missing. Run: ./scripts/fetch-deps.sh")
endif()

add_library(humlib STATIC
    external/humlib/humlib.cpp
    external/humlib/pugixml.cpp
)
target_include_directories(humlib SYSTEM PUBLIC external/humlib)
target_compile_options(humlib PRIVATE -w)

# A designated initializer leaves out the fields it doesn't need on purpose.
set(WARNING_FLAGS -Wall -Wextra -Wno-missing-field-initializers)

# The sources several targets need are a library of their own, so that each is compiled once.
# Reading and validating a query, without a score.
add_library(chorale_query STATIC
    src/ChoraleInfo.cpp
    src/ChoraleFilter.cpp
    src/VoiceMap.cpp
    src/VoiceReference.cpp
    src/JsonIO.cpp
    src/QueryValidation.cpp
    src/PatternKeys.cpp
    src/Intervals.cpp
    src/PositionReference.cpp
    src/PatternRepeat.cpp
    src/RegolaChords.cpp
)
target_include_directories(chorale_query PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/external/json/single_include
)
target_compile_options(chorale_query PRIVATE ${WARNING_FLAGS})
target_link_libraries(chorale_query PUBLIC humlib)

# What chorale-generate writes into a score. It links nothing else of the project, so that the
# corpus is generated again only if one of these changed.
add_library(chorale_generation STATIC
    src/Modulations.cpp
    src/LyricsSpines.cpp
    src/ComputedSpines.cpp
    src/LinePositions.cpp
)
target_include_directories(chorale_generation PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/external/json/single_include
)
target_compile_options(chorale_generation PRIVATE ${WARNING_FLAGS})
find_package(Threads REQUIRED)
target_link_libraries(chorale_generation PUBLIC humlib Threads::Threads)

add_library(chorale_core STATIC
    src/HumdrumChorale.cpp
    src/ChoraleLyrics.cpp
    src/KeyContext.cpp
    src/AttributeMatcher.cpp
    src/RegolaAnalysis.cpp
    src/CorpusSearch.cpp
    src/SplitScoreIntoVoices.cpp
    src/ScoreImport.cpp
    src/Segmentation.cpp
    src/Grouping.cpp
    src/GroupingExamples.cpp
    src/GroupingJson.cpp
    src/GroupMatchQueries.cpp
    src/Check.cpp
)
target_compile_options(chorale_core PRIVATE ${WARNING_FLAGS})
target_link_libraries(chorale_core PUBLIC chorale_query chorale_generation)

# glibc is slow at allocating from several threads: with jemalloc a search takes half the time.
# Linked statically, so the tools need nothing installed where they run.
option(USE_JEMALLOC "Link the tools with jemalloc if it is installed" ON)
if(USE_JEMALLOC AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_library(JEMALLOC_LIBRARY NAMES libjemalloc_pic.a libjemalloc.a)
endif()
if(JEMALLOC_LIBRARY)
    message(STATUS "Tools use jemalloc: ${JEMALLOC_LIBRARY}")
else()
    message(STATUS "Tools use the allocator of the system")
endif()

add_executable(chorale-search cli/chorale-search.cpp)
target_link_libraries(chorale-search PRIVATE chorale_core)

add_executable(chorale-segment cli/chorale-segment.cpp)
target_link_libraries(chorale-segment PRIVATE chorale_core)

add_executable(chorale-check cli/chorale-check.cpp)
target_link_libraries(chorale-check PRIVATE chorale_core)

add_executable(chorale-info cli/chorale-info.cpp)
target_link_libraries(chorale-info PRIVATE chorale_core)

add_executable(chorale-group cli/chorale-group.cpp)
target_link_libraries(chorale-group PRIVATE chorale_core)

add_executable(chorale-generate cli/chorale-generate.cpp)
target_compile_options(chorale-generate PRIVATE ${WARNING_FLAGS})
target_link_libraries(chorale-generate PRIVATE chorale_generation)

if(JEMALLOC_LIBRARY)
    foreach(tool chorale-search chorale-segment chorale-check chorale-info chorale-group chorale-generate)
        target_link_libraries(${tool} PRIVATE ${JEMALLOC_LIBRARY} ${CMAKE_DL_LIBS})
    endforeach()
endif()

install(TARGETS chorale-search chorale-segment chorale-check chorale-info chorale-group RUNTIME DESTINATION bin)

option(BUILD_TESTS "Build the minitest test binaries in tests/" ON)

if(BUILD_TESTS)
    enable_testing()

    add_executable(test_voicemap tests/test_voicemap.cpp)
    target_include_directories(test_voicemap PRIVATE tests)
    target_link_libraries(test_voicemap PRIVATE chorale_query)
    add_test(NAME voicemap COMMAND test_voicemap)

    add_executable(test_voicereference tests/test_voicereference.cpp)
    target_include_directories(test_voicereference PRIVATE tests)
    target_link_libraries(test_voicereference PRIVATE chorale_query)
    add_test(NAME voicereference COMMAND test_voicereference)

    add_executable(test_jsonio tests/test_jsonio.cpp)
    target_include_directories(test_jsonio PRIVATE tests)
    target_link_libraries(test_jsonio PRIVATE chorale_query)
    add_test(NAME jsonio COMMAND test_jsonio)

    add_executable(test_choralefilter tests/test_choralefilter.cpp)
    target_include_directories(test_choralefilter PRIVATE tests)
    target_link_libraries(test_choralefilter PRIVATE chorale_query)
    add_test(NAME choralefilter COMMAND test_choralefilter)

    add_executable(test_modulations tests/test_modulations.cpp)
    target_include_directories(test_modulations PRIVATE tests)
    target_link_libraries(test_modulations PRIVATE chorale_generation)
    add_test(NAME modulations COMMAND test_modulations)

    add_executable(test_lyricsspines tests/test_lyricsspines.cpp)
    target_include_directories(test_lyricsspines PRIVATE tests)
    target_link_libraries(test_lyricsspines PRIVATE chorale_generation)
    add_test(NAME lyricsspines COMMAND test_lyricsspines)

    add_executable(test_positionreference tests/test_positionreference.cpp)
    target_include_directories(test_positionreference PRIVATE tests)
    target_link_libraries(test_positionreference PRIVATE chorale_query)
    add_test(NAME positionreference COMMAND test_positionreference)

    add_executable(test_patternkeys tests/test_patternkeys.cpp)
    target_include_directories(test_patternkeys PRIVATE tests)
    target_link_libraries(test_patternkeys PRIVATE chorale_query)
    add_test(NAME patternkeys COMMAND test_patternkeys)

    add_executable(test_queryvalidation tests/test_queryvalidation.cpp)
    target_include_directories(test_queryvalidation PRIVATE tests)
    target_link_libraries(test_queryvalidation PRIVATE chorale_query)
    add_test(NAME queryvalidation COMMAND test_queryvalidation)

    add_executable(test_choralelyrics tests/test_choralelyrics.cpp)
    target_include_directories(test_choralelyrics PRIVATE tests)
    target_link_libraries(test_choralelyrics PRIVATE chorale_core)
    add_test(NAME choralelyrics COMMAND test_choralelyrics)

    add_executable(test_linepositions tests/test_linepositions.cpp)
    target_include_directories(test_linepositions PRIVATE tests)
    target_link_libraries(test_linepositions PRIVATE chorale_core)
    add_test(NAME linepositions COMMAND test_linepositions)

    add_executable(test_humdrumchorale tests/test_humdrumchorale.cpp)
    target_include_directories(test_humdrumchorale PRIVATE tests)
    target_link_libraries(test_humdrumchorale PRIVATE chorale_core)
    add_test(NAME humdrumchorale COMMAND test_humdrumchorale)

    add_executable(test_corpussearch tests/test_corpussearch.cpp)
    target_include_directories(test_corpussearch PRIVATE tests)
    target_link_libraries(test_corpussearch PRIVATE chorale_core)
    add_test(NAME corpussearch COMMAND test_corpussearch)

    add_executable(test_regola tests/test_regola.cpp)
    target_include_directories(test_regola PRIVATE tests)
    target_link_libraries(test_regola PRIVATE chorale_core)
    add_test(NAME regola COMMAND test_regola)

    add_executable(test_diminutions tests/test_diminutions.cpp)
    target_include_directories(test_diminutions PRIVATE tests)
    target_link_libraries(test_diminutions PRIVATE chorale_core)
    add_executable(test_diminution_test_cases tests/test_diminution_test_cases.cpp)
    target_include_directories(test_diminution_test_cases PRIVATE tests)
    target_link_libraries(test_diminution_test_cases PRIVATE chorale_core)
    # Not part of the suite until the queries find what the annotations hold, see `make test-diminutions`.

    add_executable(test_segmentation tests/test_segmentation.cpp)
    target_include_directories(test_segmentation PRIVATE tests)
    target_link_libraries(test_segmentation PRIVATE chorale_core)
    add_test(NAME segmentation COMMAND test_segmentation)

    add_executable(test_splitscoreintovoices tests/test_splitscoreintovoices.cpp)
    target_include_directories(test_splitscoreintovoices PRIVATE tests)
    target_link_libraries(test_splitscoreintovoices PRIVATE chorale_core)
    add_test(NAME splitscoreintovoices COMMAND test_splitscoreintovoices)

    add_executable(test_scoreimport tests/test_scoreimport.cpp)
    target_include_directories(test_scoreimport PRIVATE tests)
    target_link_libraries(test_scoreimport PRIVATE chorale_core)
    add_test(NAME scoreimport COMMAND test_scoreimport)

    add_executable(test_grouping tests/test_grouping.cpp)
    target_include_directories(test_grouping PRIVATE tests)
    target_link_libraries(test_grouping PRIVATE chorale_core)
    add_test(NAME grouping COMMAND test_grouping)

    add_executable(test_groupmatchqueries tests/test_groupmatchqueries.cpp)
    target_include_directories(test_groupmatchqueries PRIVATE tests)
    target_link_libraries(test_groupmatchqueries PRIVATE chorale_core)
    add_test(NAME groupmatchqueries COMMAND test_groupmatchqueries)

    add_executable(test_groupingjson tests/test_groupingjson.cpp)
    target_include_directories(test_groupingjson PRIVATE tests)
    target_link_libraries(test_groupingjson PRIVATE chorale_core)
    add_test(NAME groupingjson COMMAND test_groupingjson)

    add_executable(test_check tests/test_check.cpp)
    target_include_directories(test_check PRIVATE tests)
    target_link_libraries(test_check PRIVATE chorale_core)
    add_test(NAME check COMMAND test_check)

    add_executable(test_attributematcher tests/test_attributematcher.cpp)
    target_include_directories(test_attributematcher PRIVATE tests)
    target_link_libraries(test_attributematcher PRIVATE chorale_core)
    add_test(NAME attributematcher COMMAND test_attributematcher)

    add_executable(test_cli tests/test_cli.cpp)
    target_include_directories(test_cli PRIVATE tests ${CMAKE_CURRENT_SOURCE_DIR}/external/json/single_include)
    target_compile_definitions(test_cli PRIVATE
        CHORALE_SEARCH_BINARY="$<TARGET_FILE:chorale-search>"
        CHORALE_INFO_BINARY="$<TARGET_FILE:chorale-info>")
    add_dependencies(test_cli chorale-search chorale-info)
    add_test(NAME cli COMMAND test_cli)

    add_executable(test_fixture_results tests/test_fixture_results.cpp)
    target_include_directories(test_fixture_results PRIVATE tests)
    target_link_libraries(test_fixture_results PRIVATE chorale_core)
    add_test(NAME fixture_results COMMAND test_fixture_results)
endif()
