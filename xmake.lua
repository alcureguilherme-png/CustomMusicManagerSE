-- include subprojects
includes("lib/commonlibsse-ng")

-- set project constants
set_project("fnCustomMusicManager")
set_version("1.0.0")
set_license("GPL-3.0")
set_languages("c++23")
set_warnings("allextra")

-- add common rules
add_rules("mode.debug", "mode.releasedbg")

-- define targets
target("fnCustomMusicManager")
    add_rules("commonlibsse-ng.plugin", {
        name = "fnCustomMusicManager",
        author = "SE port",
        description = "Custom Music Manager - Skyrim SE/AE port of the native plugin"
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src", "src/third_party")
    set_pcxxheader("src/pch.h")
