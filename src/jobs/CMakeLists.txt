# Ferrix Jobs: your scheduled jobs, in plain words (designed and built
# 4 December 2026). There is no cron on Ferrix: every job is a systemd timer.
#
#   /usr/bin/ferrix-jobs                 the app (org.ferrix.Jobs)
#   /usr/bin/crontab                     Ferrix's own crontab: your jobs as cron lines
#   /usr/libexec/ferrix-job-run          runs one job for its service; keeps its history
#   /usr/libexec/ferrix-jobs-agent       in the session: notifications, the dock's count, login jobs
#   /usr/libexec/ferrix-jobs-helper      root helper for system jobs (pkexec, org.ferrix.jobs.system)
#
# The schedule, job and control code is one small library (core/), shared by
# all five and the tests (with what the app makes of systemd's signals):
#   ninja ferrix-jobs-tests && ./jobs/ferrix-jobs-tests
find_package(Qt6 REQUIRED COMPONENTS Core DBus Concurrent)

add_library(ferrix-jobs-core STATIC
    core/schedule.cpp core/schedule.h
    core/job.cpp core/job.h
    core/control.cpp core/control.h
    core/watch.cpp core/watch.h
)
target_include_directories(ferrix-jobs-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-jobs-core PUBLIC Qt6::Core)
set_target_properties(ferrix-jobs-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-jobs-core PRIVATE -Wall -Wextra)

add_executable(ferrix-job-run runner/run.cpp)
target_link_libraries(ferrix-job-run PRIVATE ferrix-jobs-core)

add_executable(ferrix-jobs-helper helper/helper.cpp)
target_link_libraries(ferrix-jobs-helper PRIVATE ferrix-jobs-core)

add_executable(ferrix-jobs-agent agent/agent.cpp)
target_link_libraries(ferrix-jobs-agent PRIVATE ferrix-jobs-core Qt6::DBus)

add_executable(ferrix-crontab crontab/crontab.cpp)
set_target_properties(ferrix-crontab PROPERTIES OUTPUT_NAME crontab)
target_link_libraries(ferrix-crontab PRIVATE ferrix-jobs-core)

foreach(tool ferrix-job-run ferrix-jobs-helper ferrix-jobs-agent ferrix-crontab)
    target_compile_options(${tool} PRIVATE -Wall -Wextra)
endforeach()
install(TARGETS ferrix-job-run ferrix-jobs-helper ferrix-jobs-agent RUNTIME DESTINATION libexec)
install(TARGETS ferrix-crontab RUNTIME DESTINATION bin)

# The app
add_subdirectory(app)

install(FILES data/org.ferrix.jobs.policy DESTINATION share/polkit-1/actions)
install(FILES data/ferrix-jobs.conf DESTINATION lib/tmpfiles.d)

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(ferrix-jobs-tests EXCLUDE_FROM_ALL tests/tst_schedule.cpp)
target_link_libraries(ferrix-jobs-tests PRIVATE ferrix-jobs-core Qt6::Test)
