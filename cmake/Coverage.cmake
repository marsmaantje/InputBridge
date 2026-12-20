# Code coverage for the unit tests (GCC and Clang, gcov based).
#
#   cmake -B build -G Ninja -DBUILD_TESTS=ON -DENABLE_COVERAGE=ON -DCMAKE_BUILD_TYPE=Debug
#   cmake --build build
#   cmake --build build --target coverage
#
# `coverage` runs ctest and then gcovr. `coverage-report` only runs gcovr, for when the
# tests already ran (CI). Reports are written to <build>/coverage/:
#
#   sonarqube.xml  SonarQube generic test coverage format (sonar.coverageReportPaths)
#   cobertura.xml  Cobertura format (sonar.cxx.coverage.reportPaths for sonar-cxx)
#   html/          browsable report, open html/index.html
#
# Needs gcovr 6 or newer (pipx install gcovr, or your distro's package). Only the test targets are
# instrumented, so SDL, liblo and the other libraries under lib/ are not.

option(ENABLE_COVERAGE "Instrument the unit tests for code coverage (GCC/Clang)" OFF)

if(NOT ENABLE_COVERAGE)
    return()
endif()

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(WARNING "ENABLE_COVERAGE needs GCC or Clang, coverage is off for ${CMAKE_CXX_COMPILER_ID}.")
    return()
endif()

if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(WARNING "ENABLE_COVERAGE gives the most accurate lines with -DCMAKE_BUILD_TYPE=Debug.")
endif()

# -fprofile-update=atomic keeps the counters correct for the multi-threaded tests.
add_compile_options(--coverage -fprofile-update=atomic -O0 -g)
add_link_options(--coverage)

# The targets are always defined. If gcovr is missing at configure time they still exist and
# fail with "gcovr: command not found" when run, so installing gcovr later needs no re-configure.
find_program(GCOVR_EXECUTABLE gcovr)
if(NOT GCOVR_EXECUTABLE)
    message(WARNING "gcovr not found (pipx install gcovr). The tests are instrumented and the "
                    "`coverage` targets exist, but they need gcovr on the PATH when you run them.")
    set(GCOVR_EXECUTABLE gcovr)
endif()

set(IB_COVERAGE_DIR "${CMAKE_BINARY_DIR}/coverage")

# Paths in the reports are relative to the repository root, which is what SonarQube expects
# when sonar-project.properties sits there. Only src/ counts: tests, GoogleTest and lib/ are
# left out. gcovr runs from the build directory so it finds the .gcno/.gcda files.
set(IB_GCOVR_COMMON
    ${GCOVR_EXECUTABLE}
    --root "${CMAKE_SOURCE_DIR}"
    --object-directory "${CMAKE_BINARY_DIR}"
    --filter "${CMAKE_SOURCE_DIR}/src/"
    --exclude-unreachable-branches
    --exclude-throw-branches
    # GoogleTest macros make gcov report some line counts that gcovr would otherwise reject.
    --gcov-ignore-parse-errors=negative_hits.warn_once_per_file
    --sonarqube "${IB_COVERAGE_DIR}/sonarqube.xml"
    --cobertura "${IB_COVERAGE_DIR}/cobertura.xml" --cobertura-pretty
    --html-details "${IB_COVERAGE_DIR}/html/index.html"
    --print-summary
)

add_custom_target(coverage-report
    COMMAND ${CMAKE_COMMAND} -E make_directory "${IB_COVERAGE_DIR}/html"
    COMMAND ${IB_GCOVR_COMMON}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Writing coverage reports to ${IB_COVERAGE_DIR}"
    VERBATIM
)

add_custom_target(coverage
    # Stale .gcda files from an older build would mix old and new line counts.
    COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_BINARY_DIR} -P "${CMAKE_CURRENT_LIST_DIR}/CleanCoverageData.cmake"
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target coverage-report
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Running the tests and writing coverage reports"
    VERBATIM
)
