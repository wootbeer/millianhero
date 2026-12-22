// Input record and replay (a step toward netplay): with BMH_INPUTREC set
// to a file path, what each controller read hands the game (each port's
// buttons and stick, in the order the game reads them) is written there;
// with BMH_INPUTPLAY set to such a file, the game is given that instead
// of the live input. Run with the sync test (BMH_SYNCTEST, the runtime's
// deterministic mode), a replay should hash the same as the run recorded.
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "bmh_input_record.h"

namespace {
    struct Read {
        int32_t port;
        int32_t response; // the controller answered
        uint32_t buttons;
        float x, y;
        bmh::inputrec::Extras extras;
    };

    FILE* record_file = nullptr;
    FILE* play_file = nullptr;
    bool checked = false;
    bool play_ended = false;

    void check() {
        if (checked) {
            return;
        }
        checked = true;
        if (const char* path = std::getenv("BMH_INPUTPLAY"); path != nullptr && path[0] != '\0') {
            play_file = std::fopen(path, "rb");
            if (play_file == nullptr) {
                std::fprintf(stderr, "[BMH] input replay: can't read %s\n", path);
            }
        }
        else if (const char* path = std::getenv("BMH_INPUTREC"); path != nullptr && path[0] != '\0') {
            record_file = std::fopen(path, "wb");
            if (record_file == nullptr) {
                std::fprintf(stderr, "[BMH] input record: can't write %s\n", path);
            }
        }
    }
}

bool bmh::inputrec::replaying() {
    check();
    return play_file != nullptr;
}

bool bmh::inputrec::replay(int port, uint16_t* buttons, float* x, float* y, Extras* extras) {
    Read read{};
    if (play_file == nullptr || std::fread(&read, sizeof(read), 1, play_file) != 1) {
        if (!play_ended) {
            play_ended = true;
            std::fprintf(stderr, "[BMH] input replay: end of the recording\n");
        }
        *buttons = 0;
        *x = *y = 0.0f;
        *extras = Extras{};
        return port == 0;
    }
    if (read.port != port) {
        std::fprintf(stderr, "[BMH] input replay: read for port %d, recorded port %d\n", port, read.port);
    }
    *buttons = (uint16_t)read.buttons;
    *x = read.x;
    *y = read.y;
    *extras = read.extras;
    return read.response != 0;
}

void bmh::inputrec::record(int port, bool response, uint16_t buttons, float x, float y, const Extras& extras) {
    check();
    if (record_file == nullptr) {
        return;
    }
    Read read{ port, response ? 1 : 0, buttons, x, y, extras };
    std::fwrite(&read, sizeof(read), 1, record_file);
    std::fflush(record_file);
}
