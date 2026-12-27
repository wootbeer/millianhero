# Run at build time (CMakeLists.txt) before a version's recompiled code is compiled: stops the build
# when RecompiledFuncs/<version>/ was made from an older bmh.<version>.toml. Code without the
# current hooks compiles and runs, only with co-op, smooth movement and the rest silently missing.
# Every bmh_ function a hook in the .toml calls has to be somewhere in the code.
#   cmake -DTOML=<file> -DFUNCS=<folder> -DVERSION=<us> -DROM=<file> -DREGEN_STAMP=<file> -DSTAMP=<file> -P ...
file(STRINGS "${TOML}" hook_lines REGEX "^[^#]*bmh_[a-z0-9_]+ *\\(")
set(wanted "")
foreach(line IN LISTS hook_lines)
    string(REGEX MATCHALL "bmh_[a-z0-9_]+ *\\(" calls "${line}")
    foreach(call IN LISTS calls)
        string(REGEX REPLACE " *\\($" "" call "${call}")
        list(APPEND wanted ${call})
    endforeach()
endforeach()
list(REMOVE_DUPLICATES wanted)

file(GLOB sources "${FUNCS}/*.c")
foreach(source IN LISTS sources)
    if (NOT wanted)
        break()
    endif()
    file(READ "${source}" text)
    foreach(name IN LISTS wanted)
        string(FIND "${text}" "${name}(" at)
        if (NOT at EQUAL -1)
            list(REMOVE_ITEM wanted ${name})
        endif()
    endforeach()
endforeach()

if (wanted)
    list(JOIN wanted ", " names)
    if (EXISTS "${ROM}")
        file(REMOVE "${REGEN_STAMP}") # the next build regenerates it
        set(fix "Build again: it will be regenerated from your ROM.")
    else()
        set(fix "Put your ROM there as\n  ${ROM}\n(tools/normalize_rom.py makes it from any dump) and build again. On Android, build on the PC first and copy RecompiledFuncs/ over.")
    endif()
    message(FATAL_ERROR "The recompiled game code in RecompiledFuncs/${VERSION}/ is out of date: it's missing ${names}.\n${fix}")
endif()
file(TOUCH "${STAMP}")
