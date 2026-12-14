#include "ui_host.c"
int main(void)
{
    ui_init();
    ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JO21AB", 6);
    memcpy(P.comment, "UV-Beacon32 test comment", 25);
    S.custom_f = 14550000u;
    for (uint32_t c = 0; c < 6; c++) {
        uint32_t cs, ce; cat_rng(c, &cs, &ce);
        printf("== %s\n", grp_nm[c]);
        for (uint32_t j = cs; j < ce; j++) { char lab[32], v[32]; mi_label(mnav[j], lab); mi_val(mnav[j], v); printf("  [%s] = [%s]\n", lab, v); }
    }
    scr = SC_MENU; mlev = 1; mcat = 5; { uint32_t ce; cat_rng(5, &mi, &ce); mi_top = mi; mi = mi + 6u; } draw_menu(1); dump("menu5.ppm");
    return 0;
}
