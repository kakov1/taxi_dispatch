cmake_minimum_required(VERSION 3.22)
project(taxi_dispatch CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(USERVER_FEATURE_POSTGRESQL ON CACHE BOOL "Enable PostgreSQL" FORCE)
set(USERVER_FEATURE_CLICKHOUSE OFF CACHE BOOL "Disable Clickhouse" FORCE)
set(USERVER_FEATURE_MONGODB OFF CACHE BOOL "Disable MongoDB" FORCE)

include(FetchContent)

FetchContent_Declare(
    userver
    GIT_REPOSITORY https://github.com/userver-framework/userver.git
    GIT_TAG c9f77729c0edce7e423def2d4a4450aa7fc9d259
)
FetchContent_MakeAvailable(userver)

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/cache/spatial_cache.cpp
    src/handlers/driver_gateway.cpp
    src/handlers/order_finish.cpp
    src/handlers/matcher.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE src)

target_link_libraries(${PROJECT_NAME} PRIVATE userver::core userver::postgresql)
file(COPY configs/static_config.yaml DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

include(CTest)
userver_setup_environment()
userver_testsuite_add_simple(TARGET taxi_dispatch)