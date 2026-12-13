# 源码工程与独立 SDK 示例使用相同源码与目标清单。
function(mkui_add_examples prefix library)
    foreach(example IN ITEMS chain_counter modular_counter workspace hello_modules window_layout)
        set(target "${prefix}${example}")
        if(example STREQUAL "window_layout")
            string(APPEND target "_demo")
        endif()
        add_executable(${target} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${example}/main.cpp")
        if(example STREQUAL "modular_counter")
            set(modular_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/modular_counter")
            target_sources(${target} PRIVATE
                FILE_SET modules TYPE CXX_MODULES
                BASE_DIRS "${modular_dir}"
                FILES
                    "${modular_dir}/counter_model.cppm"
                    "${modular_dir}/counter_controller.cppm"
                    "${modular_dir}/ui/header.cppm"
                    "${modular_dir}/ui/buttons.cppm"
                    "${modular_dir}/counter_ui.cppm"
                    "${modular_dir}/counter_window.cppm"
            )
        endif()
        set_target_properties(${target} PROPERTIES CXX_SCAN_FOR_MODULES ON)
        target_link_libraries(${target} PRIVATE ${library})
    endforeach()
endfunction()
