#ifndef BMH_RECOMP_HOOKS_H
#define BMH_RECOMP_HOOKS_H

#include <stdint.h>

// Force-included into every file in RecompiledFuncs/ (see CMakeLists.txt),
// for whatever the [[patches.hook]] text in bmh.<version>.toml needs beyond
// what N64Recomp's generated recomp.h already provides.

#ifdef __cplusplus
extern "C" {
#endif

// src/game/overlay_loader.cpp: the game has built a frame's display list, and its loader is about
// to copy a file.
void bmh_frame_built(uint8_t* rdram);
void bmh_retrace(uint8_t* rdram);
int bmh_send_picture(void);
// A picture is queued with the game's scheduler, which starts it now rather than at the next retrace.
void bmh_picture_queued(uint8_t* rdram, int32_t task_queue);
int32_t bmh_scheduler_message(int32_t message);
int bmh_starting_picture(void);
int bmh_picture_sent(void);
int bmh_picture_number(void);
int bmh_next_sent_picture(void);
void bmh_camera(uint8_t* rdram, void* ctx);
void bmh_object(uint32_t id, uint32_t part);
void bmh_object_begin(uint8_t* rdram, uint32_t at, uint32_t model);
void bmh_object_end(uint8_t* rdram, uint32_t at);
// The scene loop's countdown, held above 0 while frames are still out.
int32_t bmh_scene_countdown(int32_t countdown, int32_t frames);
void bmh_before_load(uint8_t* rdram);

// src/game/overlay_loader.cpp: the game's loader copied ROM [rom, rom + size)
// to ram.
void bmh_segment_loaded(uint8_t* rdram, uint32_t rom, int32_t ram, uint32_t size);

// src/game/game_init.cpp: the game is about to swap in a finished frame. Runs
// the menus' and mods' per-frame UI callbacks. ctx is a recomp_context*, which
// recomp.h (included after this header) defines.
void bmh_frame_swap(uint8_t* rdram, void* ctx);

// src/main/sound_volumes.cpp: the Sound tab's volumes, at the start of
// alSeqpSetVol and alSndpSetVol (bmh.<version>.toml, "Sound volumes").
uint32_t bmh_music_volume(uint8_t* rdram, uint32_t player, uint32_t volume);
uint32_t bmh_effects_volume(uint8_t* rdram, uint32_t player, uint32_t volume);

// src/game/english_text.cpp: the Japanese version with English text, as a
// menu message (its number, x and table) or the arrow beside a yes/no (its
// glyph and x) is drawn (bmh.jp.toml only: the USA version has its own
// English).
void bmh_english_message(uint8_t* rdram, int32_t message, uint64_t* x, uint64_t* table);
void bmh_english_cursor(uint64_t* glyph, uint64_t* x);
// Whether the text is English, and a letter's place in the font (s, t) from
// the Japanese font's to the USA font's.
int bmh_english_text(void);
void bmh_english_letter(uint64_t* s, uint64_t* t);
// How long a line of the story shows (its number, and the Japanese time).
int32_t bmh_english_line_time(int32_t line, int32_t jp_time);
// Where a file the game is about to load ends in the ROM.
uint32_t bmh_english_file_end(uint32_t start, uint32_t end);

// src/game/cheats.cpp: the Cheats and Hacks tabs' hooks into the game's own
// checks (bmh.<version>.toml, "Cheats").
// The save file's unlock bits (Gossick open: 0x2), as the game reads them.
uint32_t bmh_cheat_unlock_bits(uint32_t bits);
// The unlock bits the game stores for save slot `slot`, less the ones only a
// cheat added, so the save keeps the player's own progress. slots: the first
// slot's unlock byte.
uint32_t bmh_cheat_store_unlock_bits(uint8_t* rdram, uint32_t slots, uint32_t slot, uint32_t bits);
// Whether the save file has Other-Dimension Bomb n, as the game reads it.
uint32_t bmh_cheat_has_bomb(uint32_t has);
// Whether the world map shows Gossick (with Garaden cleared).
uint32_t bmh_cheat_gossick_map(uint32_t shown);
// Level Select: as the world map opens and closes, the unlock bits it reads,
// and whether it lets the player move on to the next planet or area.
void bmh_cheat_map_start(uint8_t* rdram);
void bmh_cheat_map_end(uint8_t* rdram);
uint32_t bmh_cheat_map_bits(uint32_t bits);
uint32_t bmh_cheat_map_move(uint32_t open);
// The options screen's entries, enabled[0..4]: the three ??? modes are 1-3.
void bmh_cheat_extra_modes(uint8_t* rdram, uint32_t enabled);
// The level to load was just chosen (src/game/cheats.cpp: the Test Map).
void bmh_cheat_level_chosen(uint8_t* rdram, uint32_t level);
// Keep Stats Between Sessions (USA): the empty stats load and save, given
// the file number.
void bmh_cheat_load_stats(uint8_t* rdram, int32_t file);
void bmh_cheat_save_stats(uint8_t* rdram, int32_t file);
// The stats just put in a save file, within what the game's check of a file takes.
void bmh_cheat_limit_saved_stats(uint8_t* rdram, int32_t file);
// Before the game checks a save file: one that is sound but for bomb or fire power past the limit.
void bmh_cheat_repair_file(uint8_t* rdram, int32_t file);

// src/game/coop.cpp: around the player's update in a stage.
void bmh_coop_before_player(uint8_t* rdram, void* ctx);
void bmh_coop_after_player(uint8_t* rdram, void* ctx);
// Player 2's update and draw, after player 1's.
void bmh_coop_player2_update(uint8_t* rdram, void* ctx);
void bmh_coop_player2_draw(uint8_t* rdram, void* ctx, int pass);
// Player 2's collisions and damage, after the stage's.
void bmh_coop_bombs_begin(uint8_t* rdram, void* ctx);
void bmh_coop_bombs_end(uint8_t* rdram, void* ctx);
void bmh_shadow_begin(uint8_t* rdram, int32_t shape);
void bmh_shadow_end(uint8_t* rdram);
void bmh_coop_player2_shadow(uint8_t* rdram, void* ctx);
void bmh_coop_player1_draw_begin(uint8_t* rdram, void* ctx);
void bmh_coop_player1_draw_end(uint8_t* rdram, void* ctx);
void bmh_coop_player1_collided(uint8_t* rdram, void* ctx);
void bmh_coop_player2_damage(uint8_t* rdram, void* ctx);
// The sky in widescreen (src/game/sky.cpp).
int bmh_sky_draw(uint8_t* rdram, void* ctx, int wave);
// Objects from further away (src/game/object_distance.cpp).
void bmh_objects_reset(void);
int bmh_object_asleep(uint8_t* rdram, int slot);
int bmh_object_kept(uint8_t* rdram, int slot);
int bmh_object_sound(uint8_t* rdram, void* ctx);
void bmh_objects_far(uint8_t* rdram, void* ctx);
// Which of the level's blocks to draw (src/game/terrain.cpp).
int bmh_terrain_pick(uint8_t* rdram, void* ctx);

// The scene camera's angle, as a float's bits (src/game/scene_look.cpp).
int32_t bmh_field_of_view(int32_t bits);
// How far the camera sees, from what the level says.
float bmh_far_plane(float level);
// And from how near.
float bmh_near_plane(uint8_t* rdram);
// The terrain's fog factors to go with it, and how far its fog lets one see (src/game/terrain.cpp).
int32_t bmh_terrain_fog(uint8_t* rdram, int32_t factors);
float bmh_fog_reach(uint8_t* rdram);
// The HUD (src/game/hud.cpp): around its draw, and each element by its x.
void bmh_hud_begin(uint8_t* rdram, void* ctx);
void bmh_hud_end(uint8_t* rdram, void* ctx);
void bmh_hud_element(uint8_t* rdram, void* ctx, int x);
void bmh_hud_number(uint8_t* rdram, void* ctx, int x);
// The right stick and the mouse turn the camera (src/game/free_camera.cpp).
void bmh_free_camera(uint8_t* rdram);
void bmh_free_camera_reset(void);
// The game cleared every model slot (a stage loads).
void bmh_coop_slots_cleared(uint8_t* rdram, void* ctx);

#ifdef __cplusplus
}
#endif

#endif // BMH_RECOMP_HOOKS_H
