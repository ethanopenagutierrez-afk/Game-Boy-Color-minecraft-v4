// BLOCKLAND - sandbox de bloques original para Game Boy Color
// Compilar con GBDK-2020 (ver Makefile). Solo CGB (-Wm-yC).
//
// Controles:
//   Cruz        : moverse
//   A           : saltar
//   B           : picar (mantén B + cruz para apuntar: sin moverte)
//   START       : colocar bloque (mismo apuntado que B)
//   SELECT      : siguiente bloque de la barra
//   Apuntado    : cruz = bloque delante (a los pies)
//                 ARRIBA = bloque encima, ABAJO = bloque debajo,
//                 ARRIBA + izq/der = bloque delante a la altura de la cabeza

#include <gb/gb.h>
#include <gb/cgb.h>
#include <stdint.h>

#define W 32
#define H 32

enum { AIR, GRASS, DIRT, STONE, WOOD, LEAVES, PLANKS, HUD };

// ---------- Gráficos (cada pixel es un número 0-3, 8 filas de 8) ----------
static const char *const bkg_src[8] = {
    // 0 aire
    "00000000" "00000000" "00000000" "00000000"
    "00000000" "00000000" "00000000" "00000000",
    // 1 hierba
    "22222222" "23222322" "00300300" "01000010"
    "00010000" "00100100" "01000001" "00001000",
    // 2 tierra
    "00100001" "02000100" "00010000" "10000200"
    "00020001" "00100000" "01000100" "00002000",
    // 3 piedra
    "00020000" "01000020" "00002000" "20000100"
    "00010002" "02000000" "00000201" "10020000",
    // 4 madera
    "01002010" "01002010" "00102010" "01002010"
    "01002001" "00102010" "01002010" "01002010",
    // 5 hojas
    "00200102" "10020000" "00001200" "20100020"
    "00200001" "01000210" "00020002" "10001000",
    // 6 tablones
    "22222222" "00000000" "00000100" "11111111"
    "22222222" "00000000" "00100000" "11111111",
    // 7 fondo de la barra
    "00000000" "00000000" "00000000" "00000000"
    "00000000" "00000000" "00000000" "00000000",
};

static const char *const obj_src[3] = {
    // cabeza
    "00222200" "02222220" "02111110" "01113130"
    "01111110" "01111110" "00111100" "00011000",
    // cuerpo
    "11111111" "31111113" "31111113" "11111111"
    "00222200" "00222200" "00220220" "00330330",
    // marco (cursor)
    "11111111" "10000001" "10000001" "10000001"
    "10000001" "10000001" "10000001" "11111111",
};

// 8 paletas de fondo (una por tipo de bloque, el índice de paleta == id del bloque)
static const UINT16 bkg_pal[8 * 4] = {
    RGB(14, 24, 31), RGB(31, 31, 31), RGB(26, 29, 31), RGB(14, 24, 31), // aire (cielo)
    RGB(18, 12, 6),  RGB(12, 8, 4),   RGB(8, 22, 4),   RGB(4, 15, 3),   // hierba
    RGB(18, 12, 6),  RGB(12, 8, 4),   RGB(22, 15, 8),  RGB(8, 5, 3),    // tierra
    RGB(16, 16, 16), RGB(11, 11, 11), RGB(21, 21, 21), RGB(7, 7, 7),    // piedra
    RGB(17, 11, 5),  RGB(11, 7, 3),   RGB(21, 15, 8),  RGB(8, 5, 2),    // madera
    RGB(5, 17, 4),   RGB(3, 11, 3),   RGB(9, 24, 6),   RGB(2, 7, 2),    // hojas
    RGB(24, 18, 10), RGB(17, 12, 6),  RGB(28, 22, 13), RGB(12, 8, 4),   // tablones
    RGB(4, 4, 6),    RGB(10, 10, 12), RGB(20, 20, 22), RGB(31, 31, 31), // barra
};

static const UINT16 obj_pal[4 * 4] = {
    RGB(0, 0, 0), RGB(28, 21, 16), RGB(10, 6, 3),   RGB(2, 2, 2),    // cabeza
    RGB(0, 0, 0), RGB(5, 21, 25),  RGB(6, 6, 20),   RGB(28, 21, 16), // cuerpo
    RGB(0, 0, 0), RGB(31, 28, 4),  RGB(31, 28, 4),  RGB(31, 28, 4),  // cursor barra
    RGB(0, 0, 0), RGB(31, 31, 31), RGB(31, 31, 31), RGB(31, 31, 31), // cursor objetivo
};

// ---------- Estado ----------
static UINT8 world[W * H];
static UINT8 hgt[W];
static UINT8 hud[20];
static INT16 px, py;     // posición del jugador (esquina sup. izq., en píxeles del mundo)
static INT8 vy;
static INT8 face = 1;
static UINT8 sel = 0;
static UINT16 rng_state;

static UINT8 rnd(void) {
    rng_state = rng_state * 25173u + 13849u;
    return (UINT8)(rng_state >> 8);
}

static void make_tile(UINT8 *out, const char *s) {
    UINT8 r, c, lo, hi, v;
    for (r = 0; r < 8; r++) {
        lo = 0;
        hi = 0;
        for (c = 0; c < 8; c++) {
            v = (UINT8)(s[(r << 3) + c] - '0');
            lo = (UINT8)((lo << 1) | (v & 1));
            hi = (UINT8)((hi << 1) | ((v >> 1) & 1));
        }
        out[r << 1] = lo;
        out[(r << 1) + 1] = hi;
    }
}

static void gen_world(void) {
    UINT8 x, y, h, r;
    INT8 cur = 16, last = -10, dx, dy;
    INT16 idx;

    for (x = 0; x < W; x++) {
        r = rnd() & 7;
        if (r == 0) cur--;
        else if (r == 1) cur++;
        if (cur < 12) cur = 12;
        if (cur > 20) cur = 20;
        hgt[x] = (UINT8)cur;
    }
    for (x = 0; x < W; x++) {
        h = hgt[x];
        for (y = 0; y < H; y++) {
            world[((UINT16)y << 5) + x] =
                (y < h) ? AIR : (y == h) ? GRASS : (y < h + 4) ? DIRT : STONE;
        }
    }
    // árboles
    for (x = 2; x < 30; x++) {
        if ((INT8)x - last >= 4 && (x < 14 || x > 18) && (rnd() & 7) == 0) {
            h = hgt[x];
            for (dy = 1; dy <= 3; dy++)
                world[((UINT16)(h - dy) << 5) + x] = WOOD;
            for (dy = 4; dy <= 5; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    idx = ((INT16)(h - dy) << 5) + x + dx;
                    if (world[idx] == AIR) world[idx] = LEAVES;
                }
            }
            world[((UINT16)(h - 6) << 5) + x] = LEAVES;
            last = (INT8)x;
        }
    }
}

static UINT8 solid(INT16 x, INT16 y) {
    if (x < 0 || y < 0 || x >= 256 || y >= 256) return 1;
    return world[((UINT16)(y >> 3) << 5) + (UINT16)(x >> 3)] != AIR;
}

static UINT8 blocked_h(INT16 ex) {
    return solid(ex, py) || solid(ex, py + 8) || solid(ex, py + 15);
}

static void put_block(UINT8 tx, UINT8 ty, UINT8 t) {
    world[((UINT16)ty << 5) + tx] = t;
    VBK_REG = 0;
    set_bkg_tile_xy(tx, ty, t);
    VBK_REG = 1;
    set_bkg_tile_xy(tx, ty, t); // atributo = paleta = id del bloque
    VBK_REG = 0;
}

static UINT8 aim(UINT8 k, INT16 *tx, INT16 *ty) {
    INT16 cx = (px + 4) >> 3;
    if ((k & J_UP) && (k & (J_LEFT | J_RIGHT))) {
        *tx = cx + face;
        *ty = (py + 3) >> 3;
    } else if (k & J_UP) {
        *tx = cx;
        *ty = (py >> 3) - 1;
    } else if (k & J_DOWN) {
        *tx = cx;
        *ty = ((py + 15) >> 3) + 1;
    } else {
        *tx = cx + face;
        *ty = (py + 12) >> 3;
    }
    return (*tx >= 0 && *tx < W && *ty >= 0 && *ty < H);
}

static UINT8 hits_player(INT16 tx, INT16 ty) {
    INT16 bx = tx << 3, by = ty << 3;
    return !(px + 6 < bx || px + 1 > bx + 7 || py + 15 < by || py > by + 7);
}

void main(void) {
    UINT8 keys, prev = 0, pressed, i, grounded, frame = 0, t;
    INT16 tx, ty, cam_x, cam_y, ny;
    INT8 n, s;
    UINT8 buf[8 * 16];

    rng_state = ((UINT16)DIV_REG << 8) | DIV_REG;
    if (rng_state == 0) rng_state = 1;

    DISPLAY_OFF;

    // tiles de fondo en 0..7, de sprite en 8..10 (comparten VRAM)
    for (i = 0; i < 8; i++) make_tile(buf + (i << 4), bkg_src[i]);
    set_bkg_data(0, 8, buf);
    for (i = 0; i < 3; i++) make_tile(buf + (i << 4), obj_src[i]);
    set_sprite_data(8, 3, buf);

    set_bkg_palette(0, 8, bkg_pal);
    set_sprite_palette(0, 4, obj_pal);

    gen_world();
    VBK_REG = 0;
    set_bkg_tiles(0, 0, W, H, world);
    VBK_REG = 1;
    set_bkg_tiles(0, 0, W, H, world);
    VBK_REG = 0;

    // barra de bloques (ventana, una fila abajo)
    for (i = 0; i < 20; i++) hud[i] = HUD;
    for (i = 0; i < 6; i++) hud[1 + 2 * i] = i + 1;
    set_win_tiles(0, 0, 20, 1, hud);
    VBK_REG = 1;
    set_win_tiles(0, 0, 20, 1, hud);
    VBK_REG = 0;
    move_win(7, 136);

    set_sprite_tile(0, 8);
    set_sprite_tile(1, 9);
    set_sprite_tile(2, 10);
    set_sprite_tile(3, 10);
    set_sprite_prop(0, 0);
    set_sprite_prop(1, 1);
    set_sprite_prop(2, 2);
    set_sprite_prop(3, 3);

    px = 16 * 8;
    py = (INT16)(hgt[16] - 2) * 8;
    vy = 0;

    SHOW_BKG;
    SHOW_WIN;
    SHOW_SPRITES;
    DISPLAY_ON;

    while (1) {
        wait_vbl_done();
        frame++;
        keys = joypad();
        pressed = keys & ~prev;
        prev = keys;

        if (keys & J_LEFT) face = -1;
        if (keys & J_RIGHT) face = 1;

        // movimiento horizontal (bloqueado mientras apuntas)
        if (!(keys & (J_B | J_START))) {
            if (keys & J_LEFT) {
                for (i = 0; i < 2; i++)
                    if (!blocked_h(px)) px--;
            } else if (keys & J_RIGHT) {
                for (i = 0; i < 2; i++)
                    if (!blocked_h(px + 7)) px++;
            }
        }

        // salto y gravedad
        grounded = solid(px + 1, py + 16) || solid(px + 6, py + 16);
        if ((pressed & J_A) && grounded) vy = -4;
        if ((frame & 1) && vy < 5) vy++;

        n = (vy < 0) ? -vy : vy;
        s = (vy < 0) ? -1 : 1;
        while (n--) {
            ny = py + s;
            if (s > 0) {
                if (solid(px + 1, ny + 15) || solid(px + 6, ny + 15)) { vy = 0; break; }
            } else {
                if (solid(px + 1, ny) || solid(px + 6, ny)) { vy = 0; break; }
            }
            py = ny;
        }

        // cámara
        cam_x = px - 76;
        cam_y = py - 64;
        if (cam_x < 0) cam_x = 0;
        if (cam_x > 96) cam_x = 96;
        if (cam_y < 0) cam_y = 0;
        if (cam_y > 112) cam_y = 112;
        move_bkg((UINT8)cam_x, (UINT8)cam_y);

        // sprites del jugador
        t = (face < 0) ? S_FLIPX : 0;
        set_sprite_prop(0, 0 | t);
        set_sprite_prop(1, 1 | t);
        move_sprite(0, (UINT8)(px - cam_x + 8), (UINT8)(py - cam_y + 16));
        move_sprite(1, (UINT8)(px - cam_x + 8), (UINT8)(py - cam_y + 24));

        // selección de bloque
        if (pressed & J_SELECT) sel = (sel + 1) % 6;
        move_sprite(2, (UINT8)(8 * (1 + 2 * sel) + 8), 152);

        // apuntado, picar y colocar
        if ((keys & (J_B | J_START)) && aim(keys, &tx, &ty)) {
            move_sprite(3, (UINT8)(tx * 8 - cam_x + 8), (UINT8)(ty * 8 - cam_y + 16));
            t = world[((UINT16)ty << 5) + (UINT16)tx];
            if ((pressed & J_B) && t != AIR && ty < H - 1) {
                put_block((UINT8)tx, (UINT8)ty, AIR);
            } else if ((pressed & J_START) && t == AIR && !hits_player(tx, ty)) {
                put_block((UINT8)tx, (UINT8)ty, sel + 1);
            }
        } else {
            move_sprite(3, 0, 0);
        }
    }
}
