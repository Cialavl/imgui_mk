# 只部署文档。源码和 SDK 的目录结构不同，安装时按实际目标转换相对链接。
cmake_minimum_required(VERSION 4.5)
if (NOT IS_ABSOLUTE "${CMAKE_INSTALL_PREFIX}")
    message(FATAL_ERROR "部署文档需要指定 SDK 安装目录 CMAKE_INSTALL_PREFIX")
endif()
get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(manual "${CMAKE_INSTALL_PREFIX}/docs")
file(GLOB lessons RELATIVE "${repo}" "${repo}/tutorials/lessons/*.md")
set(pages
    README.md docs/mkui-design.md docs/mkui-acceptance.md
    docs/archive/mkui-legacy.md
    docs/archive/mkui-acceptance-2026-12-13.md
    docs/archive/mkui-code-review-2026-12-13.md
    tutorials/README.md ${lessons} test/README.md)
if (EXISTS "${repo}/apps/gallery/README.md")
    list(APPEND pages apps/gallery/README.md)
endif()

function(mkui_manual_path source out)
    string(REGEX REPLACE "^(docs|apps)/" "" name "${source}")
    set(${out} "${manual}/${name}" PARENT_SCOPE)
endfunction()

foreach(page IN LISTS pages)
    mkui_manual_path("${page}" dest)
    get_filename_component(folder "${dest}" DIRECTORY)
    get_filename_component(origin "${repo}/${page}" DIRECTORY)
    file(READ "${repo}/${page}" content)

    # 只匹配仓库相对路径，保留同页锚点和外部链接。
    string(REGEX MATCHALL "\\[[^][\n]+\\]\\([a-zA-Z0-9_./-]+(#[^)\n]+)?\\)" links "${content}")
    foreach(link IN LISTS links)
        string(REGEX MATCH "^\\[([^][\n]+)\\]\\(([^)#]+)(#[^)]+)?\\)$" match "${link}")
        set(label "${CMAKE_MATCH_1}")
        set(anchor "${CMAKE_MATCH_3}")
        get_filename_component(source "${origin}/${CMAKE_MATCH_2}" ABSOLUTE)
        file(RELATIVE_PATH target "${repo}" "${source}")
        if (target IN_LIST pages)
            mkui_manual_path("${target}" path)
        elseif (target MATCHES "^imgui_mk/modules/([^/]+[.]cppm)$")
            set(path "${CMAKE_INSTALL_PREFIX}/share/mkui/modules/${CMAKE_MATCH_1}")
        else()
            string(REPLACE "${link}" "${label}（仓库 `${target}`）" content "${content}")
            continue()
        endif()
        file(RELATIVE_PATH relative "${folder}" "${path}")
        string(REPLACE "${link}" "[${label}](${relative}${anchor})" content "${content}")
    endforeach()

    file(INSTALL DESTINATION "${folder}" TYPE FILE FILES "${repo}/${page}")
    file(WRITE "$ENV{DESTDIR}${dest}" "${content}")
endforeach()
