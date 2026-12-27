# Helper CMake para configurar ejecutables de juegos basados en Neleo::Engine
function(neleo_configure_game_target TARGET_NAME)
    set(options)
    set(oneValueArgs NAME SHORTNAME AUTHOR ICON ASSETS_DIR)
    set(multiValueArgs)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_sync_deps "")
    set(_assets_stamp "${CMAKE_CURRENT_BINARY_DIR}/.${TARGET_NAME}_assets.stamp")
    set(_sync_cmds "")
    set(_asset_inputs "")

    if(DEFINED NELEO_ENGINE_SHADERS_DIR AND EXISTS "${NELEO_ENGINE_SHADERS_DIR}")
        file(GLOB_RECURSE _neleo_shader_inputs CONFIGURE_DEPENDS "${NELEO_ENGINE_SHADERS_DIR}/*")
        list(APPEND _asset_inputs ${_neleo_shader_inputs})
        list(APPEND _sync_cmds
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/assets/shaders"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${NELEO_ENGINE_SHADERS_DIR}"
                "${CMAKE_CURRENT_BINARY_DIR}/assets/shaders"
        )
        if(WUT)
            list(APPEND _sync_cmds
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/content/shaders"
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${NELEO_ENGINE_SHADERS_DIR}"
                    "${CMAKE_CURRENT_BINARY_DIR}/content/shaders"
            )
        endif()
    endif()

    if(ARG_ASSETS_DIR AND EXISTS "${ARG_ASSETS_DIR}")
        file(GLOB_RECURSE _game_asset_inputs CONFIGURE_DEPENDS "${ARG_ASSETS_DIR}/*")
        list(APPEND _asset_inputs ${_game_asset_inputs})
        list(APPEND _sync_cmds
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${ARG_ASSETS_DIR}"
                "${CMAKE_CURRENT_BINARY_DIR}/assets"
        )
        if(WUT)
            list(APPEND _sync_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${ARG_ASSETS_DIR}"
                    "${CMAKE_CURRENT_BINARY_DIR}/content"
            )
        endif()
    endif()

    if(_sync_cmds)
        add_custom_command(
            OUTPUT "${_assets_stamp}"
            ${_sync_cmds}
            COMMAND ${CMAKE_COMMAND} -E touch "${_assets_stamp}"
            DEPENDS ${_asset_inputs}
            COMMENT "Sincronizando shaders y assets de ${TARGET_NAME}..."
        )
        add_custom_target(${TARGET_NAME}_sync_neleo_assets ALL DEPENDS "${_assets_stamp}")
        add_dependencies(${TARGET_NAME} ${TARGET_NAME}_sync_neleo_assets)
        set(_sync_deps "${TARGET_NAME}_sync_neleo_assets")
    endif()

    if(WUT)
        wut_create_rpx(${TARGET_NAME})
        if(ARG_NAME)
            if(NOT ARG_SHORTNAME)
                set(ARG_SHORTNAME "${ARG_NAME}")
            endif()
            if(NOT ARG_AUTHOR)
                set(ARG_AUTHOR "Neleo Developer")
            endif()
            file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/content")
            set(_wuhb_args
                NAME "${ARG_NAME}"
                SHORTNAME "${ARG_SHORTNAME}"
                AUTHOR "${ARG_AUTHOR}"
                CONTENT "${CMAKE_CURRENT_BINARY_DIR}/content"
            )
            if(ARG_ICON AND EXISTS "${ARG_ICON}")
                list(APPEND _wuhb_args ICON "${ARG_ICON}")
            endif()
            wut_create_wuhb(${TARGET_NAME} ${_wuhb_args})
            if(TARGET ${TARGET_NAME}_wuhb AND _sync_deps)
                add_dependencies(${TARGET_NAME}_wuhb ${_sync_deps})
            endif()
        endif()
    endif()
endfunction()
