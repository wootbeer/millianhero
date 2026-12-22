# Cross-compiling (the Android build, see android/PLAN.md).
#
# Some tools run during the build: file_to_c (shaders, icon, mods), N64Recomp
# and RSPRecomp (game code and audio microcode from the ROM). Built by this
# project they would be built for the target, which the build machine can't
# run. So when cross-compiling:
#
# - file_to_c comes from a desktop build of this project, through
#   BMH_HOST_TOOLS_DIR (its build folder, where file_to_c ends up), and is
#   given to rt64 and the rules below as an imported target.
# - The ROM-derived sources aren't regenerated: RecompiledFuncs/<version>/ (for
#   at least one version) and rsp/aspMain.cpp must already exist, made by a
#   desktop build with the ROMs in place. The versions found are the versions
#   the build supports.

if (NOT CMAKE_CROSSCOMPILING)
    return()
endif()

set(BMH_HOST_TOOLS_DIR "" CACHE PATH "Build folder of a desktop build of this project, for its file_to_c (needed when cross-compiling)")

if (CMAKE_HOST_WIN32)
    set(bmh_host_exe_suffix ".exe")
else()
    set(bmh_host_exe_suffix "")
endif()

set(bmh_host_file_to_c "${BMH_HOST_TOOLS_DIR}/file_to_c${bmh_host_exe_suffix}")
if (NOT BMH_HOST_TOOLS_DIR OR NOT EXISTS "${bmh_host_file_to_c}")
    message(FATAL_ERROR
        "Cross-compiling needs a file_to_c built for this machine. Build the desktop version "
        "first (see BUILDING.md), then pass its build folder as -DBMH_HOST_TOOLS_DIR=<folder> "
        "(Android Studio: bmh.hostToolsDir=<folder> in android/local.properties). "
        "Looked for: ${bmh_host_file_to_c}")
endif()
add_executable(file_to_c IMPORTED GLOBAL)
set_target_properties(file_to_c PROPERTIES IMPORTED_LOCATION "${bmh_host_file_to_c}")
message(STATUS "Cross-compiling: using host file_to_c at ${bmh_host_file_to_c}")

set(bmh_missing_inputs "")
set(bmh_found_versions "")
foreach (ver IN ITEMS us jp)
    file(GLOB bmh_recompiled_funcs "${CMAKE_SOURCE_DIR}/RecompiledFuncs/${ver}/*.c")
    if (bmh_recompiled_funcs AND EXISTS "${CMAKE_SOURCE_DIR}/RecompiledFuncs/${ver}/recomp_overlays.inl")
        list(APPEND bmh_found_versions ${ver})
    endif()
endforeach()
if (NOT bmh_found_versions)
    list(APPEND bmh_missing_inputs "RecompiledFuncs/us/ or RecompiledFuncs/jp/ (*.c and recomp_overlays.inl)")
endif()
if (NOT EXISTS "${CMAKE_SOURCE_DIR}/rsp/aspMain.cpp")
    list(APPEND bmh_missing_inputs "rsp/aspMain.cpp")
endif()
if (bmh_missing_inputs)
    list(JOIN bmh_missing_inputs "\n  " bmh_missing_list)
    message(FATAL_ERROR
        "Cross-compiling uses the sources generated from the ROM by a desktop build, and these "
        "are missing:\n  ${bmh_missing_list}\n"
        "Build the desktop version once with the ROMs in place (see BUILDING.md); it writes them "
        "into this checkout.")
endif()
message(STATUS "Cross-compiling with the generated versions: ${bmh_found_versions}")
