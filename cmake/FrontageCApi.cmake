set(FRONTAGE_GAME_API_DIR "${FRONTAGE_ENGINE_ROOT}/build" CACHE PATH "Directory containing frontage-game.h, .lib and .dll")
set(FRONTAGE_CAPI_DIR "${FRONTAGE_ENGINE_ROOT}/samplegame/build" CACHE PATH "Directory containing the sample-game frontage-client.h, .lib and .dll")

# Migrate the old default when it now points to the communication-only DLL.
if(FRONTAGE_CAPI_DIR STREQUAL "${FRONTAGE_ENGINE_ROOT}/build"
        AND EXISTS "${FRONTAGE_ENGINE_ROOT}/samplegame/build/frontage-client.h")
    if(EXISTS "${FRONTAGE_CAPI_DIR}/frontage-client.h")
        file(STRINGS "${FRONTAGE_CAPI_DIR}/frontage-client.h" old_sample_api REGEX "extern.*SampleGameAPIVersion")
    endif()
    if(NOT old_sample_api)
        set(FRONTAGE_CAPI_DIR "${FRONTAGE_ENGINE_ROOT}/samplegame/build" CACHE PATH "Directory containing the sample-game C API artifacts" FORCE)
    endif()
endif()

function(frontage_import_api target stem directory version_function script)
    foreach(extension h lib dll)
        if(NOT EXISTS "${directory}/${stem}.${extension}")
            message(FATAL_ERROR "Missing ${directory}/${stem}.${extension}. Run ${script} in the backend checkout.")
        endif()
    endforeach()
    file(STRINGS "${directory}/${stem}.h" api REGEX "extern.*${version_function}")
    if(NOT api)
        message(FATAL_ERROR "${directory}/${stem}.h lacks ${version_function}. Run ${script} in the backend checkout.")
    endif()
    add_library(Frontage::${target} SHARED IMPORTED)
    set_target_properties(Frontage::${target} PROPERTIES
        IMPORTED_IMPLIB "${directory}/${stem}.lib"
        IMPORTED_LOCATION "${directory}/${stem}.dll"
        INTERFACE_INCLUDE_DIRECTORIES "${directory}")
    add_custom_target(frontage_${target}_runtime
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Frontage::${target}>" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
        VERBATIM)
    message(STATUS "Frontage ${target} C API: ${directory}")
endfunction()

frontage_import_api(Client frontage-client "${FRONTAGE_CAPI_DIR}" SampleGameAPIVersion samplegame/tools/build-windows-client.ps1)
frontage_import_api(Game frontage-game "${FRONTAGE_GAME_API_DIR}" FrontageGameAPIVersion tools/build-windows-game.ps1)

set(FRONTAGE_ONLINE_CLI "${FRONTAGE_GAME_API_DIR}/frontage.exe" CACHE FILEPATH "Frontage CLI with online matchmaking support")
if(EXISTS "${FRONTAGE_ONLINE_CLI}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FRONTAGE_ONLINE_CLI}")
    set(FRONTAGE_STARTER_DECK "${CMAKE_CURRENT_BINARY_DIR}/frontage-starter-deck.json")
    execute_process(COMMAND "${FRONTAGE_ONLINE_CLI}" -starter-deck 1
        OUTPUT_FILE "${FRONTAGE_STARTER_DECK}" RESULT_VARIABLE starter_deck_result ERROR_QUIET)
    if(starter_deck_result STREQUAL "0")
        add_custom_target(frontage_online_runtime
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FRONTAGE_ONLINE_CLI}"
                "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/frontage.exe"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FRONTAGE_STARTER_DECK}"
                "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
            VERBATIM)
    endif()
endif()

# Released models for "AIと対戦". The client loads them from models/ beside the executable.
set(FRONTAGE_MODEL_DIR "${FRONTAGE_ENGINE_ROOT}/rl/models" CACHE PATH "Directory containing duel.safetensors and ctf.safetensors")
set(FRONTAGE_MODELS)
foreach(model duel ctf)
    if(EXISTS "${FRONTAGE_MODEL_DIR}/${model}.safetensors")
        list(APPEND FRONTAGE_MODELS "${FRONTAGE_MODEL_DIR}/${model}.safetensors")
    endif()
endforeach()
if(FRONTAGE_MODELS)
    add_custom_target(frontage_models_runtime
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/models"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${FRONTAGE_MODELS} "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/models"
        VERBATIM)
    message(STATUS "Frontage models: ${FRONTAGE_MODELS}")
else()
    message(STATUS "Frontage models: none in ${FRONTAGE_MODEL_DIR}; AI matches are disabled")
endif()

function(frontage_copy_capi target)
    add_dependencies(${target} frontage_Client_runtime)
endfunction()
