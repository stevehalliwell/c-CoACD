cmake_minimum_required(VERSION 3.24)
project(CoACD LANGUAGES C CXX)

include(GNUInstallDirs)
include(CTest)
option(COACD_WITH_OPENVDB "Enable mesh repair using a compiler-matched OpenVDB package" OFF)

set(coacd_sources
    public/coacd.cpp public/coacd_c.cpp
    src/bvh.cpp src/clip.cpp src/cost.cpp src/decimate.cpp src/deps_cdt.cpp
    src/deps_quickhull.cpp src/deps_score.cpp src/deps_sobol.cpp src/extrude.cpp
    src/io.cpp src/mcts.cpp src/merge.cpp src/merge_score.cpp src/mesh_validation.cpp
    src/model_obj.cpp src/preprocess.cpp src/process.cpp src/shape.cpp
    src/cdt/cdt_cap_arena.c src/cdt/cdt_predicates.c src/deps_local_hull.c
    src/deps_quickhull_arena.c src/score_kd3.c src/triangle_intersection.c)

if(COACD_WITH_OPENVDB)
    if(NOT TARGET OpenVDB::openvdb)
        find_package(OpenVDB REQUIRED)
    endif()
    list(APPEND coacd_sources src/preprocess_vdb.cpp)
endif()

add_library(_coacd SHARED ${coacd_sources})
add_library(coacd STATIC ${coacd_sources})
target_compile_definitions(coacd PUBLIC COACD_STATIC)
if(WIN32)
    set_target_properties(_coacd PROPERTIES RUNTIME_OUTPUT_NAME lib_coacd)
endif()

foreach(target _coacd coacd)
    set_target_properties(${target} PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
        C_VISIBILITY_PRESET hidden)
    target_include_directories(${target} PRIVATE src PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/public>")
    if(MSVC)
        target_compile_definitions(${target} PRIVATE _USE_MATH_DEFINES NOMINMAX)
        target_compile_options(${target} PRIVATE /bigobj /fp:precise
            $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
    endif()
    if(COACD_WITH_OPENVDB)
        target_compile_definitions(${target} PRIVATE COACD_WITH_OPENVDB)
        target_link_libraries(${target} PRIVATE OpenVDB::openvdb)
    endif()
endforeach()

add_executable(main main.cpp)
target_compile_features(main PRIVATE cxx_std_20)
target_link_libraries(main PRIVATE coacd)
if(MSVC)
    target_compile_definitions(main PRIVATE _USE_MATH_DEFINES NOMINMAX)
endif()

install(TARGETS _coacd coacd main)
install(FILES public/coacd.h public/coacd_c.h public/coacd_export.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/CoACD)
install(FILES src/score_kd3.license.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/CoACD RENAME score-kd3.txt)
foreach(notice cdt cdt_partition cdt_predicates)
    install(FILES src/cdt/${notice}.license.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/CoACD RENAME ${notice}.txt)
endforeach()

if(BUILD_TESTING)
    add_executable(check_coacd_c tests/check_coacd_c.c)
    target_compile_features(check_coacd_c PRIVATE c_std_17)
    target_link_libraries(check_coacd_c PRIVATE _coacd)
    add_test(NAME coacd_c COMMAND check_coacd_c)

    add_executable(check_preprocess tests/check_preprocess.cpp)
    target_compile_features(check_preprocess PRIVATE cxx_std_20)
    target_compile_definitions(check_preprocess PRIVATE COACD_EXPECT_REPAIR=$<BOOL:${COACD_WITH_OPENVDB}>)
    target_link_libraries(check_preprocess PRIVATE _coacd)
    add_test(NAME preprocess COMMAND check_preprocess)
endif()
