# Ferrix Workflows (canvas boards "Workflows" and "WorkflowsDesktop", designed
# and decided 4 December 2026): workflows drawn as diagrams. Boxes are actions
# Ferrix's own apps offer (Files, Ferrix Pictures, Ferrix Reader first), wires
# carry files between them, and starters run them: files dropped on its icon,
# right-click in Files, new files in a folder, a USB drive, set times (a job
# in Ferrix Jobs, Ferrix's only scheduler), logging in, a Wi-Fi network.
#
#   /usr/bin/ferrix-workflows                 the app (org.ferrix.Workflows);
#                                             `--run ID [FILE…]` hands over to the runner
#   /usr/libexec/ferrix-workflow-run          runs (or tries) one workflow
#   /usr/libexec/ferrix-workflows-agent       in the session: folders, drives, Wi-Fi, logging in
#
# Tests: ninja ferrix-workflows-tests && ./workflows/ferrix-workflows-tests
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui DBus Qml Quick Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WF_ARCHIVE REQUIRED IMPORTED_TARGET libarchive)

# The apps' own engines: Ferrix Pictures' (picturesengine) and Ferrix Reader's safe reader
if(NOT TARGET picturesengine)
    include(${CMAKE_SOURCE_DIR}/pictures/engine.cmake)
endif()
if(NOT TARGET ferrix-pdf-render)
    add_subdirectory(${CMAKE_SOURCE_DIR}/reader/render ${CMAKE_BINARY_DIR}/reader/render)
endif()

# Ferrix Jobs' schedule and job code, for "At set times": Jobs' own library
# when Jobs is built alongside (it comes first), else a copy of it, so a
# Workflows-only dev build works too
if(TARGET ferrix-jobs-core)
    set(WF_JOBS_CORE ferrix-jobs-core)
else()
    add_library(wf-jobscore STATIC
        ${CMAKE_SOURCE_DIR}/jobs/core/schedule.cpp ${CMAKE_SOURCE_DIR}/jobs/core/schedule.h
        ${CMAKE_SOURCE_DIR}/jobs/core/job.cpp ${CMAKE_SOURCE_DIR}/jobs/core/job.h
        ${CMAKE_SOURCE_DIR}/jobs/core/control.cpp ${CMAKE_SOURCE_DIR}/jobs/core/control.h
    )
    target_include_directories(wf-jobscore PUBLIC ${CMAKE_SOURCE_DIR}/jobs/core)
    target_link_libraries(wf-jobscore PUBLIC Qt6::Core)
    set_target_properties(wf-jobscore PROPERTIES POSITION_INDEPENDENT_CODE ON AUTOMOC ON)
    set(WF_JOBS_CORE wf-jobscore)
endif()

# The workflow, its actions' list, trust, run records and starters: what the
# app, the runner, the agent and Files all read
add_library(ferrix-workflows-core STATIC
    core/flow.cpp core/flow.h
    core/catalog.cpp core/catalog.h
    core/trust.cpp core/trust.h
    core/records.cpp core/run.h
    core/starters.cpp core/starters.h
)
target_include_directories(ferrix-workflows-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-workflows-core PUBLIC Qt6::Core ${WF_JOBS_CORE})
set_target_properties(ferrix-workflows-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-workflows-core PRIVATE -Wall -Wextra)

# What the boxes do, and running them (the runner and the tests)
add_library(ferrix-workflows-engine STATIC
    engine/run.cpp
    engine/actions.cpp engine/actions.h
)
target_include_directories(ferrix-workflows-engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine ${CMAKE_SOURCE_DIR}/common/pdfrender ${CMAKE_SOURCE_DIR}/pictures)
target_link_libraries(ferrix-workflows-engine PUBLIC ferrix-workflows-core picturesengine ferrixpdfrender PkgConfig::WF_ARCHIVE Qt6::Gui Qt6::DBus)
target_compile_options(ferrix-workflows-engine PRIVATE -Wall -Wextra)

add_executable(ferrix-workflow-run engine/main.cpp)
target_link_libraries(ferrix-workflow-run PRIVATE ferrix-workflows-engine)
target_compile_options(ferrix-workflow-run PRIVATE -Wall -Wextra)
install(TARGETS ferrix-workflow-run RUNTIME DESTINATION libexec)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/agent/agent.cpp)
    add_executable(ferrix-workflows-agent agent/agent.cpp)
    target_link_libraries(ferrix-workflows-agent PRIVATE ferrix-workflows-core Qt6::DBus)
    target_include_directories(ferrix-workflows-agent PRIVATE ${CMAKE_SOURCE_DIR}/common)   # mountwatch.h
    target_compile_options(ferrix-workflows-agent PRIVATE -Wall -Wextra)
    install(TARGETS ferrix-workflows-agent RUNTIME DESTINATION libexec)
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()

install(FILES data/ferrix-workflows.xml DESTINATION share/mime/packages)

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(ferrix-workflows-tests EXCLUDE_FROM_ALL tests/tst_workflows.cpp)
target_link_libraries(ferrix-workflows-tests PRIVATE ferrix-workflows-engine Qt6::Test)
