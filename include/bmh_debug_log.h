#pragma once
// BMH_DEBUG_LOG=1 in the environment prints what the game does at startup and
// now and then while it runs (segment loads, frames) to stdout.
namespace bmh {
    bool debug_log_enabled();
}
