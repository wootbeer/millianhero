#ifndef __BMH_SECOND_PLAYER_H__
#define __BMH_SECOND_PLAYER_H__

// The Second Player option (src/main/second_player.cpp): a second controller,
// or the only one beside a keyboard, joins as player 2, a second Bomberman (src/game/coop.cpp).
namespace bmh::second_player {
    // Watches for player 2's controller joining or leaving. Called with the
    // game's controller reads.
    void update();
    // Each update of a stage (src/game/coop.cpp): player 2 can join, and has their own controls.
    void in_stage();
    // Whether player 2 has a controller (in netplay: whether the joiner is
    // still in, as the session's reads say).
    bool joined();
    // Netplay, each sweep of reads (src/main/main.cpp): player 2 is the
    // joiner, in the game while this is true.
    void set_netplay_present(bool present);
}

#endif
