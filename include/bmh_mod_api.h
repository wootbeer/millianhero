#pragma once
// Functions the game exports to mods (RECOMP_IMPORT("*", ...)).
namespace bmh {
    // recomp_printf (src/main/mod_printf.cpp).
    void register_printf_export();
}
