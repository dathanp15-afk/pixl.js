#include "../common/driver.h"
#include "spritebank.h"

#define GROUND_Y      56
#define PLAYER_X      24
#define PLAYER_SIZE   8
#define GRAVITY       4     // 4/4 = 1.0 px/frame^2 (snappy fall)
#define JUMP_VEL     -12    // -12/4 = -3.0 px/frame (lower, tighter jump)
#define MAX_FALL      28    // 28/4 = 7 px/frame max fall
#define TOTAL_TILES   240   // 240 * 8px = 1920px level length
#define LEVEL_LENGTH  (TOTAL_TILES * 8)

// 8 curated, guaranteed-beatable 8-tile chunks (0 = empty, 1 = spike, 2 = block)
static const uint8_t CHUNKS[8][8] = {
  {0, 0, 1, 0, 0, 0, 0, 0}, // Single spike
  {0, 0, 1, 1, 0, 0, 0, 0}, // Double spike
  {0, 1, 1, 1, 0, 0, 0, 0}, // Triple spike
  {0, 2, 2, 2, 0, 0, 0, 0}, // Low platform
  {0, 2, 2, 0, 0, 1, 0, 0}, // Platform then spike
  {0, 1, 0, 0, 2, 2, 2, 0}, // Spike then platform
  {0, 2, 2, 1, 1, 2, 2, 0}, // Bridge over spikes
  {0, 1, 0, 0, 0, 1, 0, 0}  // Rhythm double-tap
};

static uint8_t level_tiles[TOTAL_TILES];
static uint32_t rng_state = 0x12345678;

static uint8_t next_rand(void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return (uint8_t)(rng_state & 0xFF);
}

static void generate_level(void) {
  // First 16 tiles (128px) always safe runway
  for (int i = 0; i < 16; i++) {
    level_tiles[i] = 0;
  }
  // Fill middle with random beatable chunks
  for (int i = 16; i <= TOTAL_TILES - 16; i += 8) {
    uint8_t c = next_rand() & 7;
    for (int j = 0; j < 8; j++) {
      level_tiles[i + j] = CHUNKS[c][j];
    }
  }
  // Last 8 tiles clear finish line
  for (int i = TOTAL_TILES - 8; i < TOTAL_TILES; i++) {
    level_tiles[i] = 0;
  }
}

static uint8_t get_tile_at(int world_x) {
  if (world_x < 0 || world_x >= LEVEL_LENGTH) return 0;
  return level_tiles[world_x / 8];
}

static void draw_frame(int player_y, int scroll_x, uint8_t progress, uint8_t state) {
  for (uint8_t page = 0; page < 8; page++) {
    JOY_OLED_data_start(page);
    for (uint8_t x = 0; x < 128; x++) {
      uint8_t byte_out = 0x00;

      if (page == 0) {
        if (x >= 14 && x <= 114) {
          if (x == 14 || x == 114) byte_out |= 0x3C;
          else if ((x - 14) <= progress) byte_out |= 0x3C;
          else byte_out |= 0x24;
        }
      }

      if (page == 7) {
        byte_out |= 0x01;
        if (((x + scroll_x) & 3) == 0) byte_out |= 0x06;
      }

      if (page == 6) {
        int world_x = scroll_x + x;
        uint8_t tile = get_tile_at(world_x);
        uint8_t sprite_col = world_x & 7;
        if (tile == 1) byte_out |= GD_SPIKE[sprite_col];
        else if (tile == 2) byte_out |= GD_BLOCK[sprite_col];
      }

      if (x >= PLAYER_X && x < PLAYER_X + PLAYER_SIZE) {
        uint8_t col = x - PLAYER_X;
        int p_top = player_y;
        int p_bot = player_y + 7;
        int page_top = page * 8;
        int page_bot = page_top + 7;

        if (p_bot >= page_top && p_top <= page_bot) {
          uint8_t spr = GD_CUBE[col];
          int shift = p_top - page_top;
          if (shift == 0) byte_out |= spr;
          else if (shift > 0) byte_out |= (spr << shift);
          else byte_out |= (spr >> (-shift));
        }
      }

      if (state == 2 && (page == 0 || page == 7)) {
        byte_out ^= 0xFF;
      }

      JOY_OLED_send(byte_out);
    }
    JOY_OLED_end();
  }
}

int tiny_gd_run(void) {
  JOY_init();
  uint8_t need_new_level = 1;

  while (1) {
    int player_y_fp = (GROUND_Y - PLAYER_SIZE) * 4;
    int vel_y_fp = 0;
    int scroll_x = 0;
    uint8_t on_ground = 1;

    // Wait for button press to start (also randomizes seed based on timing)
    while (1) {
      rng_state += 17;
      draw_frame(player_y_fp / 4, 0, 0, 0);
      if (JOY_act_pressed()) {
        if (need_new_level) {
          generate_level();
          need_new_level = 0;
        }
        JOY_sound(120, 40);
        JOY_DLY_ms(150);
        break;
      }
      JOY_idle();
      if (JOY_exit()) return 0;
    }

    while (1) {
      rng_state++;
      if (JOY_act_pressed() && on_ground) {
        vel_y_fp = JUMP_VEL;
        on_ground = 0;
        JOY_sound(150, 20);
      }

      vel_y_fp += GRAVITY;
      if (vel_y_fp > MAX_FALL) vel_y_fp = MAX_FALL;
      player_y_fp += vel_y_fp;
      scroll_x += 3;

      int player_y = player_y_fp / 4;
      int prev_y = (player_y_fp - vel_y_fp) / 4;

      on_ground = 0;
      if (player_y >= GROUND_Y - PLAYER_SIZE) {
        player_y = GROUND_Y - PLAYER_SIZE;
        player_y_fp = player_y * 4;
        vel_y_fp = 0;
        on_ground = 1;
      }

      uint8_t crashed = 0;
      for (int px = PLAYER_X + 1; px <= PLAYER_X + 6; px++) {
        uint8_t tile = get_tile_at(scroll_x + px);
        if (tile == 1) {
          if (player_y + PLAYER_SIZE > 50) crashed = 1;
        } else if (tile == 2) {
          if (player_y + PLAYER_SIZE > 48) {
            if (vel_y_fp >= 0 && (prev_y + PLAYER_SIZE) <= 50) {
              player_y = 48 - PLAYER_SIZE;
              player_y_fp = player_y * 4;
              vel_y_fp = 0;
              on_ground = 1;
            } else {
              crashed = 1;
            }
          }
        }
      }

      uint8_t progress = (uint8_t)((scroll_x * 100) / LEVEL_LENGTH);
      if (progress > 100) progress = 100;

      if (crashed) {
        JOY_sound(60, 120);
        draw_frame(player_y, scroll_x, progress, 1);
        JOY_DLY_ms(500);
        break; // Keeps same level on crash so you can beat it!
      }

      if (scroll_x >= LEVEL_LENGTH) {
        JOY_sound(100, 80);
        JOY_sound(140, 150);
        draw_frame(player_y, scroll_x, 100, 2);
        need_new_level = 1; // Triggers a brand-new level on the next run!
        JOY_DLY_ms(1200);
        break;
      }

      draw_frame(player_y, scroll_x, progress, 0);
      JOY_DLY_ms(20);
      JOY_idle();
      if (JOY_exit()) return 0;
    }
  }
}
