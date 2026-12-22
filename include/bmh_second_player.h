#ifndef __BMH_SECOND_PLAYER_H__
#define __BMH_SECOND_PLAYER_H__

// The Second Player option (src/main/second_player.cpp): a second controller
// joins as player 2, a second Bomberman (src/game/coop.cpp).
namespace bmh::second_player {
    // Watches for player 2's controller joining or leaving. Called with the
    // game's controller reads.
    void update();
    // Whether player 2 has a controller.
    bool joined();
}

#endif
