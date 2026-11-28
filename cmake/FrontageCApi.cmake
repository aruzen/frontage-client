set(FRONTAGE_CAPI_DIR "${FRONTAGE_ENGINE_ROOT}/build" CACHE PATH "Directory containing frontage-client.h, .lib and .dll")
foreach(file frontage-client.h frontage-client.lib frontage-client.dll)
    if(NOT EXISTS "${FRONTAGE_CAPI_DIR}/${file}")
        message(FATAL_ERROR "Missing Frontage C API artifact: ${FRONTAGE_CAPI_DIR}/${file}")
    endif()
endforeach()
file(STRINGS "${FRONTAGE_CAPI_DIR}/frontage-client.h" sample_api REGEX "extern.*SampleGameAPIVersion")
if(NOT sample_api)
    message(FATAL_ERROR "The supplied Frontage DLL header lacks the sample-game API. Run tools/build-windows-client.ps1 in the backend checkout first.")
endif()
add_library(Frontage::Client SHARED IMPORTED)
set_target_properties(Frontage::Client PROPERTIES
    IMPORTED_IMPLIB "${FRONTAGE_CAPI_DIR}/frontage-client.lib"
    IMPORTED_LOCATION "${FRONTAGE_CAPI_DIR}/frontage-client.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${FRONTAGE_CAPI_DIR}")
add_custom_target(frontage_capi_runtime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Frontage::Client>" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
    VERBATIM)
function(frontage_copy_capi target)
    add_dependencies(${target} frontage_capi_runtime)
endfunction()
message(STATUS "Frontage C API: ${FRONTAGE_CAPI_DIR}")
