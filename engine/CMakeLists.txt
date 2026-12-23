# The Quids Axonanon engine. Plain C++17, no JUCE, no plugin code: the four stages and the loop (Loop.h), the scales (Scales.h),
# the CC stream (CcStream, from Func Tione) and the whole engine: song position, keys, notes, CC (Engine).

add_library(qax_engine STATIC
    src/CcStream.cpp
    src/Engine.cpp
)

target_include_directories(qax_engine PUBLIC include)
target_compile_features(qax_engine PUBLIC cxx_std_17)
# The loop counts in whole numbers. This keeps the note times (floating point) from differing between processors too.
target_compile_options(qax_engine PRIVATE -ffp-contract=off)

if(QAX_BUILD_TESTS)
    add_executable(qax_engine_test tests/engine_test.cpp)
    target_link_libraries(qax_engine_test PRIVATE qax_engine)
    target_compile_options(qax_engine_test PRIVATE -ffp-contract=off)
    add_test(NAME engine COMMAND qax_engine_test)

    # Both engines in a chain: Quids Axonanon into Vates IV 0.2.1 (an exact copy of its engine).
    add_executable(qax_chain_test tests/vates_chain_test.cpp
        tests/vates-0.2.1/Edit.cpp tests/vates-0.2.1/Engine.cpp tests/vates-0.2.1/Factory.cpp tests/vates-0.2.1/State.cpp)
    target_include_directories(qax_chain_test PRIVATE tests/vates-0.2.1)
    target_link_libraries(qax_chain_test PRIVATE qax_engine)
    add_test(NAME chain COMMAND qax_chain_test)

    # Writes the engine's real MIDI stream to stdout; the mapper test (Node.js) feeds it through the Scripter mapper.
    add_executable(qax_ccdump tests/ccdump.cpp)
    target_link_libraries(qax_ccdump PRIVATE qax_engine)

    find_program(NODE_EXE node)
    if(NODE_EXE)
        add_test(NAME mapper
                 COMMAND ${CMAKE_COMMAND} -E env
                         QAX_CCDUMP=$<TARGET_FILE:qax_ccdump>
                         ${NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js
                         ${CMAKE_SOURCE_DIR}/tools/mapper/Quids-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/FuncTione-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Ogdoad-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Cellomata-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Cyfucked-Mapper.js)
    endif()
endif()
