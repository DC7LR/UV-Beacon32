/* wx_hw.h - low-level Baofeng UV-32 drivers derived from WaveX 9.0 (src/main.c), GPL-3.0.
 * Copyright (C) WaveX authors (https://wavexradio.com). Modified and adapted for UV-Beacon32
 * (changes include GPS HDOP/geoid NMEA parsing, side-key handling, font/glyph additions,
 * Bluetooth update integration and glue code). WaveX main.c line ranges are noted per section. */
/* ---- WaveX main.c 1-129: registers, cable serial, loader-frame watch, delay ---- */
/* uv32-fw: custom firmware 7.4 for the Baofeng UV-32. Loaded through the radio's update loader
 * at 0x08001000; the loader is not touched. Transmit exists from 0.2: only while the talk button
 * is held, only inside 144-148 MHz, 420-450 MHz and on GMRS channels and repeater inputs, at a fixed low power setting, 3 minutes at most.
 *
 * Hardware facts are in ../docs/HARDWARE.md (taken from the factory program; receive, screen and keys
 * confirmed on the radio). The FM broadcast part follows the factory routines 0x0800889C
 * (start-up) and 0x0800DA6C (tune) and is not yet confirmed on the radio.
 */
#include <stdint.h>

#define R32(a) (*(volatile uint32_t *)(a))
#define R16(a) (*(volatile uint16_t *)(a))

#define GPIOA 0x48000000u
#define GPIOB 0x48000400u
#define GPIOC 0x48000800u
#define GPIOD 0x48000C00u
#define GPIOF 0x48001400u
#define MODER   0x00
#define OTYPER  0x04
#define OSPEEDR 0x08
#define PUPDR   0x0C
#define IDR     0x10
#define ODR     0x14
#define BSRR    0x18
#define BRR     0x28
#define RCC_AHBENR R32(0x40021014u)

#define SYST_CSR R32(0xE000E010u)
#define SYST_RVR R32(0xE000E014u)
#define SYST_CVR R32(0xE000E018u)
#define SCB_AIRCR R32(0xE000ED0Cu)

#define U_ISR R32(0x4001381Cu)
#define U_ICR R32(0x40013820u)
#define U_RDR R32(0x40013824u)
#define U_TDR R32(0x40013828u)

#define LCD_CS  (1u << 10)   /* PC10 */
#define LCD_DC  (1u << 11)   /* PC11 */
#define LCD_WR  (1u << 12)   /* PC12 */
#define LCD_RST (1u << 6)    /* PF6 */
#define LCD_BL  (1u << 4)    /* PA4 */
#define WIDTH  240u
#define HEIGHT 320u

/* ---- serial port, exactly as the loader left it ---------------------------------- */
static uint32_t hist_hi, hist_lo;

static void restart(void)
{
    SCB_AIRCR = 0x05FA0004u;
    for (;;)
        ;
}

/* Watch for the loader's "enter update mode" frame: AA 42 00 00 00 83 F4 EF. */
static uint32_t lk_ff;
static void poll(void)
{
    if (R32(0x40013800u) & 0x20u)                  /* Bluetooth: its interrupt takes the bytes */
        return;
    uint32_t s = U_ISR;
    if (s & 0x0Fu)
        U_ICR = 0x0Fu;
    if (s & 0x20u) {
        uint32_t b = U_RDR & 0xFFu;
        hist_hi = (hist_hi << 8) | (hist_lo >> 24);
        hist_lo = (hist_lo << 8) | b;
        lk_ff = b == 0xFFu ? lk_ff + 1u : 0;        /* 8.5: a run of FF bytes is wavexradio.com knocking */
        if (hist_hi == 0xAA420000u && hist_lo == 0x0083F4EFu)
            restart();
    }
}

static volatile uint32_t u1q_r, u1q_w, u1q_on;  /* Bluetooth: bytes go out by interrupt (the module's serial is slow) */
static volatile uint8_t u1q[256];
static void put(uint32_t c)
{
    if (u1q_on) {
        uint32_t pm;
        __asm__ volatile("mrs %0, primask" : "=r"(pm));
        while (u1q_w - u1q_r >= 255u)             /* full: wait, or send one ourselves if interrupts are off */
            if ((pm & 1u) && (U_ISR & 0x80u)) {
                U_TDR = u1q[u1q_r & 255u];
                u1q_r++;
            }
        u1q[u1q_w & 255u] = (uint8_t)c;
        u1q_w++;
        R32(0x40013800u) |= 0x80u;               /* the send interrupt */
        return;
    }
    while (!(U_ISR & 0x80u))
        ;
    U_TDR = c & 0xFFu;
}

static void puts_(const char *s)
{
    while (*s)
        put((uint8_t)*s++);
}

static void put_hex(uint32_t v, int digits)
{
    for (int i = (digits - 1) * 4; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15u]);
}

static void eol(void)
{
    put('\r');
    put('\n');
}

static void say(const char *s)
{
    put('#');
    puts_(s);
    eol();
}

static void delay_ms(uint32_t ms)
{
    while (ms--) {
        while (!(SYST_CSR & 0x10000u))
            poll();
    }
}
/* ---- WaveX main.c 131-649: pins, screen bus, keys, radio-chip bus, udiv, text, battery ADC ---- */
/* ---- pins ---------------------------------------------------------------------------- */
static void make_output(uint32_t port, uint32_t pin)
{
    uint32_t sh = pin * 2u;
    R32(port + OTYPER) &= ~(1u << pin);
    R32(port + OSPEEDR) |= 3u << sh;
    R32(port + PUPDR) &= ~(3u << sh);
    R32(port + MODER) = (R32(port + MODER) & ~(3u << sh)) | (1u << sh);
}

static void make_input_pullup(uint32_t port, uint32_t pin)
{
    uint32_t sh = pin * 2u;
    R32(port + MODER) &= ~(3u << sh);
    R32(port + PUPDR) = (R32(port + PUPDR) & ~(3u << sh)) | (1u << sh);
}

static void pins_init(void)
{
    RCC_AHBENR |= (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 22);   /* ports A, B, C, D, F */
    (void)RCC_AHBENR;
    R32(GPIOA + BRR) = LCD_BL;
    R32(GPIOC + BSRR) = LCD_CS | LCD_DC | LCD_WR;
    R32(GPIOF + BSRR) = LCD_RST;
    for (uint32_t i = 8; i < 16; i++)
        make_output(GPIOB, i);
    make_output(GPIOC, 10);
    make_output(GPIOC, 11);
    make_output(GPIOC, 12);
    make_output(GPIOF, 6);
    make_output(GPIOA, 4);
    for (uint32_t i = 2; i < 6; i++)             /* keypad columns */
        make_input_pullup(GPIOB, i);
    make_input_pullup(GPIOF, 7);                 /* the two keys with their own pins */
    make_input_pullup(GPIOD, 2);
}

/* ---- screen bus: the same order of edges as the factory program ------------------- */
static inline void bus(uint32_t b)
{
    R16(GPIOB + ODR) = (uint16_t)((R16(GPIOB + ODR) & 0x00FFu) | (b << 8));
}

static void wr_byte(uint32_t b)
{
    R32(GPIOC + BRR) = LCD_WR;
    bus(b);
    __asm__ volatile("nop");
    R32(GPIOC + BSRR) = LCD_WR;
}

static void lcd_cmd(uint32_t c)
{
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BRR) = LCD_DC;
    wr_byte(c);
    R32(GPIOC + BSRR) = LCD_CS;
}

static void lcd_data(uint32_t d)
{
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
    wr_byte(d);
    R32(GPIOC + BSRR) = LCD_CS;
}

static void lcd_data16(uint32_t d)
{
    lcd_data(d >> 8);
    lcd_data(d & 0xFFu);
}

static const uint8_t init_seq[] = {
    0xB2, 5, 0x05, 0x05, 0x00, 0x33, 0x33,
    0xB7, 1, 0x35,
    0xC0, 1, 0x2C,
    0xC2, 1, 0x01,
    0xC3, 1, 0x0F,
    0xC4, 1, 0x20,
    0xC6, 1, 0x11,
    0xD0, 2, 0xA4, 0xA1,
    0xE8, 1, 0x03,
    0xE9, 3, 0x09, 0x09, 0x08,
    0xBB, 1, 0x3F,
    0xE0, 14, 0xD0, 0x05, 0x09, 0x09, 0x08, 0x14, 0x28, 0x33, 0x3F, 0x07, 0x13, 0x14, 0x28, 0x30,
    0xE1, 14, 0xD0, 0x05, 0x09, 0x09, 0x08, 0x03, 0x24, 0x32, 0x32, 0x3B, 0x14, 0x13, 0x28, 0x2F,
    0x36, 1, 0xC0,
    0x3A, 1, 0x05,
    0x21, 0,
    0x29, 0
};

static void lcd_init(void)
{
    R32(GPIOF + BSRR) = LCD_RST;
    delay_ms(5);
    R32(GPIOF + BRR) = LCD_RST;
    delay_ms(15);
    R32(GPIOF + BSRR) = LCD_RST;
    delay_ms(150);
    lcd_cmd(0x11);
    delay_ms(150);
    for (uint32_t i = 0; i < sizeof init_seq;) {
        uint32_t n;
        lcd_cmd(init_seq[i++]);
        for (n = init_seq[i++]; n; n--)
            lcd_data(init_seq[i++]);
    }
}

static uint32_t cx(uint32_t c);
static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    color = cx(color);
    if (!w || !h || x >= WIDTH || y >= HEIGHT)
        return;
    if (x + w > WIDTH)
        w = WIDTH - x;
    if (y + h > HEIGHT)
        h = HEIGHT - y;
    lcd_cmd(0x2A);
    lcd_data16(x);
    lcd_data16(x + w - 1);
    lcd_cmd(0x2B);
    lcd_data16(y);
    lcd_data16(y + h - 1);
    lcd_cmd(0x2C);
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
    for (uint32_t n = w * h; n; n--) {
        wr_byte(color >> 8);
        wr_byte(color & 0xFFu);
    }
    R32(GPIOC + BSRR) = LCD_CS;
}

#include "fonts.h"
#include "ub_de_font.h"

/* ---- keys ---------------------------------------------------------------------------- */
#define K_NONE  0xFFu
#define K_MULTI 0xFEu
#define K_SIDE0 0x20u                         /* PD2 (upper side key S1) */
#define K_SIDE1 0x21u                         /* PF7 (lower side key S2, hold 3s = SOS) */

static void settle(void)
{
    for (volatile uint32_t i = 0; i < 400u; i++)
        ;
}

/* The key held down: row * 4 + column for the matrix (row 0 = the two keys wired to ground,
   rows 1-4 = PB12-PB15; columns 0-3 = PB2-PB5), K_SIDE0/1 for the two single keys, K_MULTI if
   more than one is down, or K_NONE. Every row is looked at, so two keys are never mistaken
   for one. */
static uint32_t scan(void)
{
    uint32_t found = K_NONE, count = 0, ground;
    if (!(R16(GPIOD + IDR) & (1u << 2))) {
        found = K_SIDE0;
        count++;
    }
    if (!(R16(GPIOF + IDR) & (1u << 7))) {
        found = K_SIDE1;
        count++;
    }
    R32(GPIOB + BSRR) = 0xF000u;                 /* no row driven: only the keys wired to ground show */
    settle();
    ground = (~(uint32_t)R16(GPIOB + IDR) >> 2) & 0xFu;
    for (uint32_t c = 0; c < 4; c++)
        if ((ground >> c) & 1u) {
            found = c;
            count++;
        }
    for (uint32_t r = 1; r < 5; r++) {
        R32(GPIOB + BSRR) = 0xF000u;
        R32(GPIOB + BRR) = 0x0800u << r;         /* row 1 = PB12 ... row 4 = PB15 */
        settle();
        uint32_t v = (~(uint32_t)R16(GPIOB + IDR) >> 2) & 0xFu & ~ground;
        for (uint32_t c = 0; c < 4; c++)
            if ((v >> c) & 1u) {
                found = r * 4 + c;
                count++;
            }
    }
    R32(GPIOB + BSRR) = 0xF000u;                 /* leave the lines high, as the screen bus idles */
    return count > 1 ? K_MULTI : found;
}


/* ---- radio chip bus, same order of edges as the factory routines 0x0800F868 / 0x0800F3A0 ---- */
#define RF_SCK (1u << 13)
#define RF_SDA (1u << 14)
#define RF_SCN (1u << 15)
#define RX_A   (1u << 0)      /* PC0 */
#define TX_A   (1u << 1)      /* PC1: never driven high here */
#define TX_B   (1u << 2)      /* PC2: never driven high here */
#define RX_B   (1u << 3)      /* PC3 */
#define SPK    (1u << 4)      /* PC4 */
#define LAMP   (1u << 7)      /* PC7 */

static void rf_wait(void)
{
    for (volatile uint32_t i = 0; i < 30u; i++)
        ;
}

static void rf_byte(uint32_t b)
{
    for (uint32_t i = 0; i < 8; i++, b <<= 1) {
        R32(GPIOC + BRR) = RF_SCK;
        if (b & 0x80u)
            R32(GPIOC + BSRR) = RF_SDA;
        else
            R32(GPIOC + BRR) = RF_SDA;
        rf_wait();
        R32(GPIOC + BSRR) = RF_SCK;
        rf_wait();
    }
}

static void rf_end(void)
{
    R32(GPIOC + BSRR) = RF_SCN;
    rf_wait();
    R32(GPIOC + BRR) = RF_SCK | RF_SDA;
}

static void rf_write(uint32_t reg, uint32_t val)
{
    R32(GPIOC + BRR) = RF_SCN;
    rf_wait();
    rf_byte(reg);
    rf_byte(val >> 8);
    rf_byte(val);
    rf_end();
}

static uint32_t rf_read(uint32_t reg)
{
    uint32_t v = 0;
    R32(GPIOC + BRR) = RF_SCN;
    rf_wait();
    rf_byte(reg | 0x80u);
    R32(GPIOC + BRR) = RF_SCK;
    rf_wait();
    R32(GPIOC + MODER) &= ~(3u << 28);            /* data line becomes an input */
    for (uint32_t i = 0; i < 16; i++) {
        R32(GPIOC + BSRR) = RF_SCK;
        rf_wait();
        v = (v << 1) | ((R16(GPIOC + IDR) >> 14) & 1u);
        R32(GPIOC + BRR) = RF_SCK;
        rf_wait();
    }
    R32(GPIOC + MODER) |= 1u << 28;               /* and an output again, as the factory routine does */
    rf_end();
    return v;
}

/* What the factory start-up routine (0x0800DE00) writes, in its order. */
static const uint8_t rf_init_seq[] = {      /* register, value high, value low */
    0x00,0x80,0x00,0x00,0x00,0x00,0x37,0x9d,0x1f,0x10,0x03,0x18,0x11,0x03,0x3a,0x12,0x03,0xdb,0x13,0x03,0xde,0x14,0x02,0x10,0x49,0x2a,0x32,0x7b,0x73,0xdc,0x17,0x78,0x29,0x1c,0x04,0x22,0x1d,0x2a,0xab,0x1e,0x4c,0x58,0x1f,0x16,0x57,0x3e,0x94,0xc6,0x73,0x66,0x81,0x77,0x88,0xef,0x28,0x0b,0x40,0x29,0xaa,0x00,0x2a,0x66,0x00,0x2c,0x00,0x22,0x2f,0x98,0x90,0x53,0x20,0x28,0x7e,0x30,0x3e,0x19,0x10,0x41,0x3a,0x9a,0x7c,0x46,0x60,0x50,0x4d,0xa0,0x15,0x4e,0x5c,0x10,0x4f,0x2a,0x28,0x4c,0xe5,0x20,0x25,0x6d,0xba,0xff,0x00,0x00,0x7d,0xe9,0x12,0x48,0xb3,0xff,0x09,0x00,0x6f,0x09,0x10,0x6b,0x09,0x20,0x67,0x09,0x30,0x62,0x09,0x40,0x50,0x09,0x50,0x47,0x09,0x60,0x3a,0x09,0x70,0x2c,0x09,0x80,0x41,0x09,0x90,0x37,0x09,0xa0,0x25,0x09,0xb0,0x17,0x09,0xc0,0xe4,0x09,0xd0,0xcb,0x09,0xe0,0xb5,0x09,0xf0,0x9f,0x74,0xfe,0xf0,0x44,0x8d,0x8f,0x45,0x33,0x59
};

#ifndef WX_AU_CB                                   /* 8.5b: Australian UHF CB voice channels (contributed, #14): off unless built with WX_AU_CB=1 */
#define WX_AU_CB 0
#endif
#if WX_AU_CB
#include "au_cb.h"
#endif
#ifndef WX_PAGER                                   /* 8.5b: the POCSAG pager (contributed, issue #12/#13): off unless built with WX_PAGER=1 */
#define WX_PAGER 0
#endif

/* ---- small helpers ----------------------------------------------------------------------- */
/* The core has no divide instruction and there is no library: plain long division. */
static uint32_t __attribute__((noinline)) udiv(uint32_t n, uint32_t d, uint32_t *rem)
{
    uint32_t q = 0, r = 0;
    for (uint32_t i = 32; i--;) {
        r = (r << 1) | ((n >> i) & 1u);
        q <<= 1;
        if (r >= d) {
            r -= d;
            q |= 1u;
        }
    }
    *rem = r;
    return q;
}

/* ---- text -------------------------------------------------------------------------------- */
/* palette from the design: background 0B0F14, text F2F5F7, secondary A9B4BE, cyan 2DD4BF, blue 3B82F6,
   green 22C55E, yellow FACC15, red EF4444 */
#define C_BG    0x20u   /* 0x0000 black, as iOS dark mode */
#define C_BAR   0x21u   /* 0x0000 */
#define C_TILE  0x22u   /* 0x18E3 iOS-style card #1C1C1E */
#define C_TEXT  0x23u   /* 0xFFFF */
#define C_DIM   0x24u   /* 0x8C72 #8E8E93 */
#define C_FREQ  0x25u   /* 0xFE62 */
#define C_GREEN 0x26u   /* 0x368B #30D158 */
#define C_RED   0x27u   /* 0xF904 #FF453A */
#define C_CYAN  0x28u   /* 0x2EB7 */
#define C_BLUE  0x29u   /* 0x0C3F #0A84FF */
#define C_YEL   0x2Au   /* 0xFE62 */
#define C_SEG   0x2Bu   /* 0x39C7 #3A3A3C */
#define C_ORNG  0x2Cu   /* 0xFBE0 #FF9F0A */
#define C_PURP  0x2Du   /* 0xBADE #BF5AF2 */
#define C_GROUP 0x2Eu   /* 0x2965 #2C2C2E */
#define C_WALL  0x2Fu   /* 0x0885 wallpaper band */
#define C_SELR  0x30u   /* 0x4A69 selected settings row */
#define C_ACCENT 0x31u
/* 8.5: a colour is either one of these palette numbers (0x20 + n: as RGB565 that would be an all but black blue
   nobody draws with) or plain RGB565. The two places that put pixels on the screen (lcd_rect, text) look
   palette numbers up in pal[], so a theme can change every colour. */
#define PAL_N 18u
static uint16_t pal[PAL_N];
static const uint16_t pal0[PAL_N - 1u] = { 0x0000, 0x0000, 0x18E3, 0xFFFF, 0x8C72, 0xFE62, 0x368B, 0xF904, 0x2EB7, 0x0C3F, 0xFE62, 0x39C7, 0xFBE0, 0xBADE, 0x2965, 0x0885, 0x4A69 };
static uint32_t cx(uint32_t c)
{
    return (c >> 5) == 1u ? pal[c & 31u] : c;
}

/* The clicking knob: both lines flip on each click; the one that moves first gives the direction
   (PC9 first = clockwise). Looked at often, also while drawing, so quick turns are not lost. */
static uint32_t knob, knob_pending;
static int32_t knob_turned;

static void knob_poll(void)
{
    uint32_t now = (R16(GPIOC + IDR) >> 8) & 3u;
    if (now == knob)
        return;
    if (!knob_pending) {
        uint32_t diff = now ^ knob;
        knob_pending = diff == 2u ? 1 : diff == 1u ? 2 : 0;
    }
    knob = now;
    if ((now == 0u || now == 3u) && knob_pending) {
        knob_turned += knob_pending == 1 ? 1 : -1;
        knob_pending = 0;
    }
}

static uint32_t big_text;                         /* small text drawn in the medium size. 7.1: one font set (the
                                                     bold one); the light set went to make room (18 KB) */
#define F_BIG F0_BIG
#define F_MED F0_MED
#define F_SML (*(big_text ? &F0_MED : &F0_SML))
#define SML_W (big_text ? 11u : 8u)
#define F_S8 F0_SML                                /* always the small size: the card layout needs it */

static void lcd_window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    lcd_cmd(0x2A);
    lcd_data16(x);
    lcd_data16(x + w - 1);
    lcd_cmd(0x2B);
    lcd_data16(y);
    lcd_data16(y + h - 1);
    lcd_cmd(0x2C);
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
}

/* Whole screen to black, quickly: the data lines stay at zero and only the write line toggles. */
static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
static void lcd_clear(void)                       /* the whole screen in the background colour */
{
    lcd_rect(0, 0, WIDTH, HEIGHT, C_BG);
}

/* one colour channel, a of 3 parts foreground */
static uint32_t mix(uint32_t f, uint32_t b, uint32_t a)
{
    return ((f * a + b * (3u - a)) * 171u) >> 9;
}

/* The original glyph bytes are losslessly packed in fonts.h. Each glyph has its decoded length and an independent nibble stream. */
static uint32_t font_nibble(const uint8_t *p, uint32_t *n)
{
    uint32_t k = (*n)++, v = p[k >> 1];
    return (k & 1u) ? v & 15u : v >> 4;
}
/* Shared packed-byte decoder: both opaque text and transparent map labels consume this stream. */
static uint32_t font_packed_byte(const Font *f, const uint8_t *p, uint32_t *n)
{
    uint32_t t = font_nibble(p, n);
    if (t == 15u) { uint32_t hi = font_nibble(p, n); return (hi << 4) | font_nibble(p, n); }
    return f->dict[t];
}
static void text(const Font *f, uint32_t x, uint32_t y, const char *s, uint32_t fg, uint32_t bg)
{
    uint32_t sh[4];
    fg = cx(fg);
    bg = cx(bg);
    for (uint32_t a = 0; a < 4; a++)
        sh[a] = (mix(fg >> 11, bg >> 11, a) << 11) | (mix((fg >> 5) & 63u, (bg >> 5) & 63u, a) << 5) | mix(fg & 31u, bg & 31u, a);
    for (; *s; s++, x += f->w) {
        uint32_t ch = (uint8_t)*s, c = ch - f->first, acc = 0, left = 0, i = 0, a = 0, b = 0;
        const uint8_t *p = 0; uint32_t packed = 0, nib = 0;
        if (x + f->w > WIDTH)
            break;
        if (ch >= 0x80u && ch <= 0x86u && (f == &F0_SML || f == &F0_MED)) {
            a = 0; b = f->stride;
            p = (f == &F0_MED) ? ub_de_med[ch - 0x80u] : ub_de_sml[ch - 0x80u];
        } else
        {
            if (c < f->count) {
                a = f->lead[c];
                p = f->bits + f->off[c];
                b = a + *p++; packed = 1u;
            }
        }
        knob_poll();
        lcd_window(x, y, f->w, f->h);
        for (uint32_t n = (uint32_t)f->w * f->h; n; n--) {
            if (!left) {
                acc = 0;
                if (i >= a && i < b) {
                    if (packed) acc = font_packed_byte(f, p, &nib);
                    else acc = *p++;
                }
                i++;
                left = 4;
            }
            uint32_t px = sh[(acc >> 6) & 3u];
            acc <<= 2;
            left--;
            wr_byte(px >> 8);
            wr_byte(px & 0xFFu);
        }
        R32(GPIOC + BSRR) = LCD_CS;
    }
}

/* Key hints and other fine print: left out when the large text size is chosen (no room). */
static void hint(uint32_t x, uint32_t y, const char *s)
{
    if (!big_text)
        text(&F_SML, x, y, s, C_DIM, C_BG);
}

static char ln[32];

static void ln_clear(uint32_t n)
{
    for (uint32_t i = 0; i < sizeof ln; i++)
        ln[i] = i < n ? ' ' : 0;
}

static void ln_str(uint32_t at, const char *s)
{
    while (*s && at < sizeof ln - 1)
        ln[at++] = *s++;
}

static void ln_num(uint32_t at, uint32_t v, uint32_t n, char pad)
{
    for (uint32_t i = n; i--;) {
        uint32_t r;
        v = udiv(v, 10, &r);
        ln[at + i] = (char)('0' + r);
        if (!v && i) {
            while (i--)
                ln[at + i] = pad;
            break;
        }
    }
}

/* ---- battery: converter channel 1 (PA1), register sequence as the factory routines 0x080130C8 and
   0x08009788 use it. Every wait has a limit, so a converter that never answers cannot hang the radio. */
#define ADC_ISR    R32(0x40012400u)
#define ADC_CR     R32(0x40012408u)
#define ADC_CFGR1  R32(0x4001240Cu)
#define ADC_SMPR   R32(0x40012414u)
#define ADC_CHSELR R32(0x40012428u)
#define ADC_DR     R32(0x40012440u)
static uint32_t batt, adc_ok;                     /* batt: 8-bit reading, 0 = none */

static uint32_t adc_wait(volatile uint32_t *reg, uint32_t mask, uint32_t set)
{
    for (uint32_t i = 0; i < 200000u; i++)
        if (((*reg & mask) != 0) == set)
            return 1;
    return 0;
}

static void batt_init(void)
{
    R32(0x40021018u) |= 1u << 9;                  /* converter clock on, then a reset pulse */
    R32(0x4002100Cu) |= 1u << 9;
    R32(0x4002100Cu) &= ~(1u << 9);
    R32(GPIOA + MODER) |= 0xFu;                   /* PA1 (battery) and PA0 (9.0f: the microphone level, for VOX) analogue */
    ADC_CFGR1 = 0;
    ADC_CHSELR = 2;
    ADC_SMPR = 7;
    ADC_CR = 0x80000000u;                         /* self-calibration */
    if (!adc_wait(&ADC_CR, 0x80000000u, 0))
        return;
    ADC_CR |= 1u;
    if (!adc_wait(&ADC_ISR, 1u, 1))
        return;
    adc_ok = 1;
}

/* One 8-bit conversion of the given channel mask (2 = PA1 battery, 1 = PA0), or 0x100 if it failed. */
static uint32_t adc_sample(uint32_t chsel)
{
    if (!adc_ok)
        return 0x100;
    ADC_CHSELR = 0;
    ADC_CHSELR = chsel;
    ADC_SMPR = 7;
    ADC_CR |= 4u;
    if (!adc_wait(&ADC_ISR, 4u, 1)) {
        adc_ok = 0;
        return 0x100;
    }
    ADC_ISR = 4u;
    return (ADC_DR >> 4) & 0xFFu;
}

static void batt_read(void)
{
    uint32_t v = adc_sample(2);
    batt = v < 0x100u ? v : 0;
}

/* A fully charged pack reads 174 on the test radio. Taking full as 8.4 V (two lithium cells), one count is
   8.4 / 174 V; the bar runs from 135 (about 6.5 V, empty) to 172. */
static uint32_t batt_bar(void)
{
    uint32_t v = batt > 135u ? batt - 135u : 0;
    v = (v * 20u * 886u) >> 15;                   /* x 20 / 37 */
    return v > 20u ? 20u : v;
}

__attribute__((unused)) static uint32_t batt_tenths(void)                 /* volts x 10 */
{
    return (batt * 84u * 377u) >> 16;             /* x 84 / 174 */
}
/* ---- glue (UV-Beacon32): variables the GPS parser below refers to ---- */
static uint32_t g_fix, trip, cable_brr;
/* ---- WaveX main.c 4369-4419: GPS UART interrupt, loader jump-table handlers ---- */
/* ---- GPS ------------------------------------------------------------------------------------------
   From the factory program (0x08012FF8, 0x0800A040): the receiver is powered by taking PB0 LOW, and
   talks on USART2 (PA2 transmit, PA3 receive, alternate function 1) at 9600 baud, plain NMEA text.
   Its bytes arrive faster than the main loop turns while the screen is being drawn, so they are taken
   by an interrupt: the loader's vector for USART2 jumps through the pointer at 0x20001008. This is
   the only interrupt this firmware uses, and only while the GPS screen is open. */
#define U2_CR1 R32(0x40004400u)
#define U2_BRR R32(0x4000440Cu)
#define U2_ISR R32(0x4000441Cu)
#define U2_ICR R32(0x40004420u)
#define U2_RDR R32(0x40004424u)
#define NVIC_ISER R32(0xE000E100u)
#define NVIC_ICER R32(0xE000E180u)
#define NVIC_ICPR R32(0xE000E280u)
#define GPS_PWR (1u << 0)                          /* PB0, low = on */
static volatile uint8_t gq[256];
static volatile uint32_t gq_w;
static uint32_t gq_r, gps_bytes, gps_lines, gps_bad, gps_new, gps_view, gps_arrow;
static char gl[100];
static uint32_t gl_n;
static char g_time[9], g_lat[14], g_lon[15], g_alt[8], g_date[9];
static uint32_t g_sats, g_kn10, g_course, g_valid, g_hdop10, g_geoid_ok;
static int32_t g_lati, g_loni;                    /* position in 1/10000 minute of arc, south and west negative */

void gps_isr(void)
{
    uint32_t st = U2_ISR;
    if (st & 0x0Fu)
        U2_ICR = 0x0Fu;
    if (st & 0x20u) {
        gq[gq_w & 255u] = (uint8_t)U2_RDR;
        gq_w++;
    }
}

void idle_isr(void)
{
}

/* The loader leaves USART1's receive interrupt switched on (its own update protocol uses it). Whenever this
   firmware is not using it, a byte arriving must still be taken away, or the interrupt would fire again
   and again and freeze everything (5.5 froze that way while asking the Bluetooth chip its name). */
void u1_drain_isr(void)
{
    uint32_t st = U_ISR;
    if (st & 0x0Fu)
        U_ICR = 0x0Fu;
    if (st & 0x20u)
        (void)U_RDR;
}

/* ---- WaveX main.c 4771-4907: NMEA parser ---- */
static uint32_t hexval(char c)
{
    return c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 16u;
}

static void gcopy(char *to, const char *from, uint32_t max)
{
    uint32_t i = 0;
    for (; i + 1 < max && from[i]; i++)
        to[i] = from[i];
    to[i] = 0;
}

static uint32_t gnum10(const char *p)              /* "12.34" -> 123 (tenths) */
{
    uint32_t v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10u + (uint32_t)(*p++ - '0');
    v *= 10u;
    if (*p == '.' && p[1] >= '0' && p[1] <= '9')
        v += (uint32_t)(p[1] - '0');
    return v;
}

/* "4758.1234","N" -> "47 58.123 N" (deg = 2 digits) or "122 12.345 W" (deg = 3) */
static void gpos(char *to, const char *v, const char *hemi, uint32_t deg)
{
    uint32_t n = 0, i;
    for (i = 0; v[i]; i++)
        ;
    if (i < deg + 4u) {
        to[0] = 0;
        return;
    }
    for (i = 0; i < deg; i++)
        to[n++] = v[i];
    to[n++] = ' ';
    for (i = deg; v[i] && i < deg + 6u; i++)
        to[n++] = v[i];
    to[n++] = ' ';
    to[n++] = hemi[0] ? hemi[0] : '?';
    to[n] = 0;
}

/* "4758.1234" -> 47 * 600000 + 58.1234 * 10000 */
static int32_t gcoord(const char *v, uint32_t deg)
{
    uint32_t d = 0, m = 0, fr = 0, n = 0, i;
    for (i = 0; i < deg && v[i]; i++)
        d = d * 10u + (uint32_t)(v[i] - '0');
    for (; i < deg + 2u && v[i]; i++)
        m = m * 10u + (uint32_t)(v[i] - '0');
    if (v[i] == '.')
        for (i++; n < 4u && v[i] >= '0' && v[i] <= '9'; i++, n++)
            fr = fr * 10u + (uint32_t)(v[i] - '0');
    for (; n < 4u; n++)
        fr *= 10u;
    return (int32_t)(d * 600000u + m * 10000u + fr);
}

/* One complete line in gl (without the line end): check it, then take what we show. */
static void gps_line(void)
{
    char *f[16];
    uint32_t n = 0, sum = 0, i, star = 0;
    gps_lines++;
    if (gl[0] != '$') {
        gps_bad++;
        return;
    }
    for (i = 1; gl[i] && gl[i] != '*'; i++)
        sum ^= (uint8_t)gl[i];
    star = i;
    if (gl[star] != '*' || hexval(gl[star + 1]) * 16u + hexval(gl[star + 2]) != sum) {
        gps_bad++;
        return;
    }
    gl[star] = 0;
    f[n++] = gl + 1;
    for (i = 1; i < star && n < 16u; i++)
        if (gl[i] == ',') {
            gl[i] = 0;
            f[n++] = gl + i + 1;
        }
    if (f[0][2] == 'G' && f[0][3] == 'G' && f[0][4] == 'A' && n >= 10u) {
        g_fix = (uint32_t)(f[6][0] > '0' && f[6][0] <= '9');
        g_sats = gnum10(f[7]);
        g_sats = (g_sats * 6554u) >> 16;           /* tenths back to a whole number */
        g_hdop10 = gnum10(f[8]);
        g_geoid_ok = (n >= 12u && f[11][0] && (f[11][0] != '0' || (f[11][1] == '.' && f[11][2] != '0')));
        gcopy(g_alt, f[9], sizeof g_alt);
        if (g_fix) {
            g_lati = f[3][0] == 'S' ? -gcoord(f[2], 2) : gcoord(f[2], 2);
            g_loni = f[5][0] == 'W' ? -gcoord(f[4], 3) : gcoord(f[4], 3);
            gpos(g_lat, f[2], f[3], 2);
            gpos(g_lon, f[4], f[5], 3);
        }
        gps_new = 1;
    } else if (f[0][2] == 'R' && f[0][3] == 'M' && f[0][4] == 'C' && n >= 10u) {
        if (f[1][0] && f[1][5]) {                  /* hhmmss -> hh:mm:ss */
            g_time[0] = f[1][0]; g_time[1] = f[1][1]; g_time[2] = ':';
            g_time[3] = f[1][2]; g_time[4] = f[1][3]; g_time[5] = ':';
            g_time[6] = f[1][4]; g_time[7] = f[1][5]; g_time[8] = 0;
        }
        g_valid = f[2][0] == 'A';
        g_kn10 = gnum10(f[7]);
        if (g_valid && g_kn10 >= 10u)              /* one line a second: tenths of a knot, summed */
            trip += g_kn10;
        g_course = (gnum10(f[8]) * 6554u) >> 16;
        if (f[9][0] && f[9][5]) {                  /* ddmmyy -> dd/mm/yy */
            g_date[0] = f[9][0]; g_date[1] = f[9][1]; g_date[2] = '/';
            g_date[3] = f[9][2]; g_date[4] = f[9][3]; g_date[5] = '/';
            g_date[6] = f[9][4]; g_date[7] = f[9][5]; g_date[8] = 0;
        }
        gps_new = 1;
    }
}

/* Called from the main loop: move what the interrupt collected into lines. */
static void gps_poll(void)
{
    while (gq_r != gq_w) {
        char c = (char)gq[gq_r & 255u];
        gq_r++;
        gps_bytes++;
        if (c == '\n' || c == '\r') {
            if (gl_n) {
                gl[gl_n] = 0;
                gps_line();
            }
            gl_n = 0;
        } else if (c == '$') {
            gl[0] = c;
            gl_n = 1;
        } else if (gl_n && gl_n < sizeof gl - 1u)
            gl[gl_n++] = c;
    }
}

/* ---- WaveX main.c 6754-6872: external SPI NOR (memory chip) ---- */
/* ---- the second memory chip (serial flash) --------------------------------------------------------
   As the factory firmware uses it: SPI1 on PA5 (clock), PA6 (data in), PA7 (data out), chip select PA8,
   standard commands (03 read, 9F identity, 05/35/15 status). The factory keeps per-radio calibration
   around 0xA000 and its voice prompts from about 0x130000. This part only READS the chip. */
#define SPI1_BASE 0x40013000u
static uint32_t xf_ok;
static void xf_cs(uint32_t on);
static uint32_t xf_byte(uint32_t b);
__attribute__((unused)) static void xf_init(void)
{
    R32(0x40021018u) |= 1u << 12;                                 /* SPI1 clock */
    R32(GPIOA + BSRR) = (1u << 8) | (1u << 15);                    /* chip select high (idle); PA15 high as the factory sets it */
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~((0xFFu << 10) | (3u << 30))) | (0x2Au << 10) | (1u << 16) | (1u << 30);  /* PA5-7 alternate, PA8 and PA15 outputs */
    R32(GPIOA + 0x20) &= ~(0xFFFu << 20);                          /* PA5-7: alternate function 0 */
    R32(GPIOA + 0x08) |= (0xFFu << 10) | (3u << 30);               /* fast edges on PA5-8 and PA15, as the factory sets */
    R32(GPIOA + 0x0C) = (R32(GPIOA + 0x0C) & ~(0x3Fu << 10)) | (0x15u << 10);   /* pull-ups on PA5-7 */
    R32(SPI1_BASE + 0x00) = 0;
    R32(SPI1_BASE + 0x04) = (7u << 8) | (1u << 12);                /* 8-bit frames, receive flag at 8 bits */
    R32(SPI1_BASE + 0x00) = (1u << 9) | (1u << 8) | (5u << 3) | (1u << 2) | 3u;   /* soft select, /64 (the speed proven on this radio), master, mode 3 */
    R32(SPI1_BASE + 0x00) |= 1u << 6;
    xf_ok = 1;
    delay_ms(2);
    xf_cs(1);                                     /* wake it, in case it was left asleep */
    xf_byte(0xAB);
    xf_cs(0);
    delay_ms(1);
}

static uint32_t xf_dead;
static uint32_t xf_byte(uint32_t b)
{
    uint32_t n = 0;
    if (xf_dead)
        return 0xFFu;
    while (!(R32(SPI1_BASE + 0x08) & 2u))
        if (++n > 3000u) {
            xf_dead = 1;
            return 0xFFu;
        }
    *(volatile uint8_t *)(SPI1_BASE + 0x0C) = (uint8_t)b;
    n = 0;
    while (!(R32(SPI1_BASE + 0x08) & 1u))
        if (++n > 3000u) {
            xf_dead = 1;
            return 0xFFu;
        }
    return *(volatile uint8_t *)(SPI1_BASE + 0x0C);
}

static void xf_cs(uint32_t on)
{
    for (volatile uint32_t d = 0; d < 20u; d++)
        ;
    R32(GPIOA + (on ? BRR : BSRR)) = 1u << 8;
    for (volatile uint32_t d = 0; d < 20u; d++)
        ;
}

static void xf_read(uint32_t addr, uint8_t *to, uint32_t n)
{
    xf_cs(1);
    xf_byte(0x03);
    xf_byte(addr >> 16);
    xf_byte(addr >> 8);
    xf_byte(addr);
    while (n--)
        *to++ = (uint8_t)xf_byte(0xA5);
    xf_cs(0);
}

static uint32_t xf_id(void)
{
    uint32_t id;
    xf_cs(1);
    xf_byte(0x9F);
    id = xf_byte(0xA5) << 16;
    id |= xf_byte(0xA5) << 8;
    id |= xf_byte(0xA5);
    xf_cs(0);
    return id;
}

static uint32_t xf_bb_id(void)
{
    uint32_t id = 0, moder = R32(GPIOA + 0x00);
    R32(GPIOA + BSRR) = (1u << 5) | (1u << 7);
    R32(GPIOA + 0x00) = (moder & ~(0x3Fu << 10)) | (0x11u << 10);  /* PA5, PA7 outputs; PA6 input */
    xf_cs(1);
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t out = i < 8 ? (0x9Fu >> (7 - i)) & 1u : 1u;
        R32(GPIOA + BRR) = 1u << 5;                                /* clock low: change the output */
        R32(GPIOA + (out ? BSRR : BRR)) = 1u << 7;
        for (volatile uint32_t d = 0; d < 30u; d++)
            ;
        R32(GPIOA + BSRR) = 1u << 5;                               /* clock high: read */
        for (volatile uint32_t d = 0; d < 30u; d++)
            ;
        if (i >= 8)
            id = (id << 1) | ((R32(GPIOA + 0x10) >> 6) & 1u);
    }
    xf_cs(0);
    R32(GPIOA + 0x00) = moder;
    return id;
}


/* Whole-chip backup over the cable: lines "#xd AAAAAA <base64 of 96 bytes> CCCC" (CRC16/XMODEM of the
   96 bytes), then "#xd end SIZE". About four minutes for 2 MB. Reads only. */
static uint16_t crc16x(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0;
    while (n--) {
        c ^= (uint32_t)*p++ << 8;
        for (uint32_t i = 0; i < 8; i++)
            c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
    }
    return (uint16_t)c;
}

/* ---- WaveX main.c 7135-7161: memory chip status / write enable, cable byte read ---- */
static uint32_t xf_status(void)
{
    uint32_t v;
    xf_cs(1);
    xf_byte(0x05);
    v = xf_byte(0xA5);
    xf_cs(0);
    return v;
}

static uint32_t xf_wait(uint32_t ms)
{
    for (uint32_t t = 0; t < ms * 10u; t++) {
        if (!(xf_status() & 1u))
            return 1;
        for (volatile uint32_t d = 0; d < 800u; d++)
            ;
    }
    return 0;
}

static void xf_wren(void)
{
    xf_cs(1);
    xf_byte(0x06);
    xf_cs(0);
}

static int32_t ser_get(uint32_t ms)
{
    for (uint32_t t = 0; t < ms * 4000u; t++) {
        uint32_t st = U_ISR;
        if (st & 0x08u)
            U_ICR = 0x08u;                         /* overrun: clear and carry on (the frame check catches it) */
        if (st & 0x20u)
            return (int32_t)(U_RDR & 0xFFu);
    }
    return -1;
}

/* ---- WaveX main.c 10199-10227: memory chip deep power-down / wake ---- */
static uint32_t hw_save[5];                       /* port A mode, pulls, levels, speed, alternate functions before the chip was woken */
static void hw_release(void)
{
    if (!xf_ok)
        return;
    xf_cs(1);                                     /* deep power-down, the way it was found asleep */
    xf_byte(0xB9);
    xf_cs(0);
    R32(SPI1_BASE + 0x00) = 0;
    R32(0x40021018u) &= ~(1u << 12);              /* SPI1 clock off */
    R32(GPIOA + 0x14) = (R32(GPIOA + 0x14) & ~((0xFu << 5) | (1u << 15))) | (hw_save[2] & ((0xFu << 5) | (1u << 15)));
    R32(GPIOA + 0x20) = (R32(GPIOA + 0x20) & ~(0xFFFu << 20)) | (hw_save[4] & (0xFFFu << 20));
    R32(GPIOA + 0x08) = (R32(GPIOA + 0x08) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[3] & ((0xFFu << 10) | (3u << 30)));
    R32(GPIOA + 0x0C) = (R32(GPIOA + 0x0C) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[1] & ((0xFFu << 10) | (3u << 30)));
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[0] & ((0xFFu << 10) | (3u << 30)));
    xf_ok = 0;
}

static uint32_t xf_wake(void)                       /* 1 if this call woke the memory chip (and so must put it back) */
{
    if (xf_ok)
        return 0;
    hw_save[0] = R32(GPIOA + 0x00); hw_save[1] = R32(GPIOA + 0x0C); hw_save[2] = R32(GPIOA + 0x14);
    hw_save[3] = R32(GPIOA + 0x08); hw_save[4] = R32(GPIOA + 0x20);
    xf_dead = 0;
    xf_init();
    return 1;
}
