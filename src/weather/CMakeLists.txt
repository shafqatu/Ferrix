# Ferrix Weather (designed 6 December 2026, canvas v178; built the same day):
# today, the next 24 hours, nine days, rain and wind, official warnings, for
# places from the list on this computer (GeoNames, src/common/places.h).
#
#   /usr/bin/ferrix-weather                 the app (org.ferrix.Weather); never goes online
#   /usr/libexec/ferrix-weather-fetch       the only part that does: MET Norway's forecasts,
#                                           MeteoAlarm's and the NWS's warnings, into
#                                           ~/.cache/ferrix/weather; sealed (ferrix-seal
#                                           "weather" + AppArmor ferrix.weather-fetch)
#
# The shell shows the weather in the top bar and the clock's panel from the same
# cache (src/shell/weather.cpp compiles core/ too) and starts the fetcher while
# the computer is in use. Tests (no network; a pretend MET server):
#   tests/pretend-met.py, tests/run-tests.sh
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network)

add_library(ferrix-weather-core STATIC
    core/wxcore.cpp core/wxcore.h
    core/wxforecast.cpp core/wxforecast.h
    core/wxwarn.cpp core/wxwarn.h
)
target_include_directories(ferrix-weather-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-weather-core PUBLIC Qt6::Core)
target_compile_definitions(ferrix-weather-core PRIVATE WX_VERSION="${FERRIX_VERSION}")
set_target_properties(ferrix-weather-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(ferrix-weather-core PRIVATE -Wall -Wextra)

# The fetcher: Qt Core and Network only, no screen, no D-Bus
add_executable(ferrix-weather-fetch fetch/main.cpp ${CMAKE_SOURCE_DIR}/common/seal.h)
target_include_directories(ferrix-weather-fetch PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(ferrix-weather-fetch PRIVATE ferrix-weather-core Qt6::Network)
target_compile_options(ferrix-weather-fetch PRIVATE -Wall -Wextra)
# beside the app in the build folder, where the app looks for it in tests
set_target_properties(ferrix-weather-fetch PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/app)
install(TARGETS ferrix-weather-fetch RUNTIME DESTINATION libexec)

add_subdirectory(app)

# What the app and shell make of the cache, as JSON (tests/run-tests.sh)
add_executable(ferrix-weather-dump EXCLUDE_FROM_ALL tests/dump.cpp)
target_link_libraries(ferrix-weather-dump PRIVATE ferrix-weather-core)
set_target_properties(ferrix-weather-dump PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/app)
