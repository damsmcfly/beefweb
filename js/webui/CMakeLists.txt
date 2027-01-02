# The web interface needs no build: its files are copied as they are

file(GLOB WEBUI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*)

set(
    WEBUI_OUTPUT_FILES
    ${WEBUI_OUTPUT_DIR}/index.html
)

add_custom_command(
    OUTPUT ${WEBUI_OUTPUT_FILES}
    DEPENDS ${WEBUI_SOURCES} ${EXTLIB_LICENSES_FILE}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/src ${WEBUI_OUTPUT_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy ${EXTLIB_LICENSES_FILE} ${WEBUI_OUTPUT_DIR}/${WEBUI_LICENSES_FILE}
    COMMAND ${CMAKE_COMMAND} -E touch_nocreate ${WEBUI_OUTPUT_FILES}
    VERBATIM
)

add_custom_target(
    webui ALL
    DEPENDS ${WEBUI_OUTPUT_FILES}
    SOURCES ${WEBUI_SOURCES}
)

function(install_webui COMP DIR)
    install(
        DIRECTORY "${WEBUI_OUTPUT_DIR}/"
        DESTINATION "${DIR}/${WEBUI_ROOT}"
        COMPONENT ${COMP}
    )
endfunction()

if(ENABLE_DEADBEEF)
    install_webui(deadbeef_plugin ${DEADBEEF_INSTALL_DIR})
endif()

if(ENABLE_FOOBAR2000)
    if(OS_MAC)
        install_webui(foobar2000_plugin mac/${FOOBAR2000_PLUGIN_FILE}.component/Contents/Resources)
    else()
        install_webui(foobar2000_plugin .)
    endif()
endif()
