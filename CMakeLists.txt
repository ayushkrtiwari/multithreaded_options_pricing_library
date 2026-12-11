cmake_minimum_required(VERSION 3.16)
project(MultithreadedOptionsPricingLibrary VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(OPTPRICE_BUILD_TESTS "Build GoogleTest suite" ON)
option(OPTPRICE_BUILD_BENCHMARKS "Build pricing benchmarks" ON)
option(OPTPRICE_ENABLE_NATIVE_OPT "Enable native CPU tuning and LTO in Release" ON)

add_library(optprice INTERFACE)
target_include_directories(optprice
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_compile_features(optprice INTERFACE cxx_std_17)

find_package(Threads REQUIRED)
target_link_libraries(optprice INTERFACE Threads::Threads)

add_library(optprice_compile_options INTERFACE)
if(MSVC)
    target_compile_options(optprice_compile_options INTERFACE
        /W4
        /permissive-
        /Zc:__cplusplus
        $<$<CONFIG:Release>:/O2>
    )
else()
    target_compile_options(optprice_compile_options INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        $<$<CONFIG:Release>:-O3 -fno-math-errno>
    )
    if(OPTPRICE_ENABLE_NATIVE_OPT)
        target_compile_options(optprice_compile_options INTERFACE
            $<$<CONFIG:Release>:-march=native>
        )
    endif()
endif()

if(OPTPRICE_BUILD_TESTS)
    include(CTest)
    enable_testing()

    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(googletest)

    add_executable(optprice_tests
        tests/test_pricing.cpp
    )
    target_link_libraries(optprice_tests
        PRIVATE
            optprice
            optprice_compile_options
            GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(optprice_tests)
endif()

if(OPTPRICE_BUILD_BENCHMARKS)
    add_executable(optprice_benchmarks
        benchmarks/bench_pricing.cpp
    )
    target_link_libraries(optprice_benchmarks
        PRIVATE
            optprice
            optprice_compile_options
    )
endif()

if(OPTPRICE_ENABLE_NATIVE_OPT)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT optprice_ipo_supported OUTPUT optprice_ipo_error)
    if(optprice_ipo_supported AND TARGET optprice_benchmarks)
        set_property(TARGET optprice_benchmarks PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
endif()
