# The DUAL-APF audio engine. Plain C++17, no JUCE, no plugin code. Later plugins can reuse this folder.

add_library(dualapf_engine STATIC src/Engine.cpp)

target_include_directories(dualapf_engine PUBLIC include)
target_compile_features(dualapf_engine PUBLIC cxx_std_17)

if(DUALAPF_BUILD_TESTS)
    add_executable(dualapf_engine_test tests/engine_test.cpp)
    target_link_libraries(dualapf_engine_test PRIVATE dualapf_engine)
    add_test(NAME engine COMMAND dualapf_engine_test)
endif()
