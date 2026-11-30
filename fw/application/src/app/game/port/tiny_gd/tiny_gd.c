#include "../common/driver.h"
#include "spritebank.h"

#define GROUND_Y      56
#define PLAYER_X      24
#define PLAYER_SIZE   8
#define GRAVITY       0.75
#define JUMP_VEL     -3
#define LEVEL_LENGTH  1600

// Simple repeating obstacle pattern: 0 = empty, 1 = spike, 2 = platform block
static const uint8_t LEVEL_DATA[] = {
  0,0,0,0,0,0,0,0,
  1,0,0,0,0,0,1,1,0,0,0,0,
  2,2,2,0,0,1,0,0,2,2,0,0,
  1,1,1,0,0,0,0,2,2,2,2,0,
  0,1,0,0,2,2,0,1,0,0,2,2,
  1,1,0,0,0,2,2,2,0,0,1,1,
  1,0,0,2,2,0,0,1,1,1,0,0,
  0,0,0,0
};

#define LEVEL_COLS (sizeof(LEVEL_DATA) / sizeof(LEVEL_DATA[0]))

static uint8_t get_tile_at(int world_x) {
  if (world_x < 128 || world_x >= LEVEL_LENGTH) return 0;
  int col = (world_x / 8) % LEVEL_COLS;
  return LEVEL_DATA[col];
}

static void draw_frame(int player_y, int scroll_x, uint8_t progress, uint8_t state) {
  for (uint8_t page = 0; page < 8; page++) {
    JOY_OLED_data_start(page);
    for (uint8_t x = 0; x < 128; x++) {
      uint8_t byte_out = 0x00;

      // Top progress bar (page 0)
      if (page == 0) {
        if (x >= 14 && x <= 114) {
          if (x == 14 || x == 114) byte_out |= 0x3C;
          else if ((x - 14) <= progress) byte_out |= 0x3C;
          else byte_out |= 0x24;
        }
      }

      // Ground line at y = 56 (page 7, bit 0)
      if (page == 7) {
        byte_out |= 0x01;
        if (((x + scroll_x) & 3) == 0) byte_out |= 0x06;
      }

      // Obstacles (drawn on page 6, y = 48..55)
      if (page == 6) {
        int world_x = scroll_x + x;
        uint8_t tile = get_tile_at(world_x);
        uint8_t sprite_col = world_x & 7;
        if (tile == 1) byte_out |= GD_SPIKE[sprite_col];
        else if (tile == 2) byte_out |= GD_BLOCK[sprite_col];
      }

      // Player cube (8x8 across arbitrary Y)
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

      // Flash border on win (state == 2)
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

  while (1) {
    int player_y = GROUND_Y - PLAYER_SIZE;
    int vel_y = 0;
    int scroll_x = 0;
    uint8_t on_ground = 1;
    uint8_t tick = 0;

    // Wait for button press to start
    while (1) {
      draw_frame(player_y, 0, 0, 0);
      if (JOY_act_pressed()) {
        JOY_sound(120, 40);
        JOY_DLY_ms(150);
        break;
      }
      JOY_idle();
      if (JOY_exit()) return 0;
    }

    // Main gameplay loop
    while (1) {
      // Jump only when touching ground or top of a block
      if (JOY_act_pressed() && on_ground) {
        vel_y = JUMP_VEL;
        on_ground = 0;
        JOY_sound(150, 20);
      }

      // Apply gravity every 2 frames for smooth feel
      tick++;
      if ((tick & 1) == 0) {
        vel_y += GRAVITY;
        if (vel_y > 6) vel_y = 6;
      }
      player_y += vel_y;
      scroll_x += 3;

      // Floor collision
      on_ground = 0;
      if (player_y >= GROUND_Y - PLAYER_SIZE) {
        player_y = GROUND_Y - PLAYER_SIZE;
        vel_y = 0;
        on_ground = 1;
      }

      // Check obstacle collisions around player hitbox
      uint8_t crashed = 0;
      for (int px = PLAYER_X + 1; px <= PLAYER_X + 6; px++) {
        uint8_t tile = get_tile_at(scroll_x + px);
        if (tile == 1) {
          // Spike hitbox (y = 50..55)
          if (player_y + PLAYER_SIZE > 50) crashed = 1;
        } else if (tile == 2) {
          // Block hitbox (y = 48..55)
          if (player_y + PLAYER_SIZE > 48) {
            if (vel_y >= 0 && (player_y + PLAYER_SIZE - vel_y) <= 50) {
              // Land safely on top of block
              player_y = 48 - PLAYER_SIZE;
              vel_y = 0;
              on_ground = 1;
            } else {
              // Hit side of block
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
        break;
      }

      if (scroll_x >= LEVEL_LENGTH) {
        JOY_sound(100, 80);
        JOY_sound(140, 150);
        draw_frame(player_y, scroll_x, 100, 2);
        JOY_DLY_ms(1200);
        break;
      }

      draw_frame(player_y, scroll_x, progress, 0);
      JOY_DLY_ms(30);
      JOY_idle();
      if (JOY_exit()) return 0;
    }
  }
}
