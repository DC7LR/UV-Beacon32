/* Host renderer: compiles the real UV-Beacon32 drawing code for the PC with an ST7789 emulator and dumps PPM screenshots. */
#include <sys/mman.h>
#include <stdio.h>
#include <math.h>
#include "ub32.c"
static uint16_t FB[320][240];
static uint32_t E_cmd, E_x0, E_x1, E_y0, E_y1, E_cx, E_cy, E_nb, E_pend, E_ai; static uint8_t E_ab[4];
static void lcd_cmd(uint32_t c) { E_cmd = c & 255u; E_ai = 0; if (E_cmd == 0x2Cu) { E_cx = E_x0; E_cy = E_y0; E_nb = 0; } }
static void lcd_data(uint32_t d)
{
    d &= 255u;
    if (E_cmd == 0x2Au || E_cmd == 0x2Bu) { E_ab[E_ai & 3u] = (uint8_t)d; E_ai++; if (E_ai == 4u) { uint32_t a = (uint32_t)E_ab[0] << 8 | E_ab[1], b = (uint32_t)E_ab[2] << 8 | E_ab[3]; if (E_cmd == 0x2Au) { E_x0 = a; E_x1 = b; } else { E_y0 = a; E_y1 = b; } } }
    else if (E_cmd == 0x2Cu) { if (!E_nb) { E_pend = d; E_nb = 1; } else { E_nb = 0; if (E_cx < 240u && E_cy < 320u) FB[E_cy][E_cx] = (uint16_t)(E_pend << 8 | d); if (++E_cx > E_x1) { E_cx = E_x0; E_cy++; } } }
}
static void wr_byte(uint32_t b) { lcd_data(b); }
static void delay_ms(uint32_t ms) { (void)ms; }
static uint8_t XF[0x200000];
static void xf_read(uint32_t addr, uint8_t *to, uint32_t n) { for (uint32_t i = 0; i < n; i++) to[i] = addr + i < sizeof XF ? XF[addr + i] : 0xFF; }
static uint32_t xf_wake(void) { return 0; }
static void dump(const char *fn)
{
    FILE *f = fopen(fn, "wb"); if (!f) return; fprintf(f, "P6 240 320 255\n");
    for (int y = 0; y < 320; y++) for (int x = 0; x < 240; x++) { uint16_t v = FB[y][x]; unsigned char c[3] = { (unsigned char)((v >> 11) << 3 | (v >> 13)), (unsigned char)(((v >> 5) & 63) << 2 | ((v >> 9) & 3)), (unsigned char)((v & 31) << 3 | ((v >> 2) & 7)) }; fwrite(c, 1, 3, f); }
    fclose(f);
}
static void mapr(unsigned long a, unsigned long n) { if (mmap((void *)a, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) { perror("mmap"); } }
#include "scenes.c"
int main(int argc, char **argv)
{
    mapr(0x08000000ul, 0x40000ul); mapr(0x20000000ul, 0x10000ul); mapr(0x40000000ul, 0x08020000ul); mapr(0xE0000000ul, 0x100000ul);
    for (unsigned long i = 0; i < 0x40000ul; i++) ((volatile uint8_t *)0x08000000ul)[i] = 0xFF;
    for (unsigned long i = 0; i < sizeof XF; i++) XF[i] = 0xFF;
    R32(0xE000E010u) |= 1u << 16;
    if (argc > 2) { FILE *f = fopen(argv[2], "rb"); if (f) { size_t k = fread((void *)0x08014000ul, 1, 45056, f); (void)k; fclose(f); } }
    scenes(argc > 1 ? argv[1] : ".");
    return 0;
}
