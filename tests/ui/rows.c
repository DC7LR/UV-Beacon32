#include "ui_host.c"
static void show(const char *tag) {
  for (uint32_t c = 0; c < 6; c++) { uint32_t cs, ce; cat_rng(c, &cs, &ce);
    for (uint32_t j = cs; j < ce; j++) { char lab[32], v[40]; mi_label(mnav[j], lab); mi_val(mnav[j], v);
      uint32_t n = slen(v), ln = slen(lab), cap = n > 12u ? 12u : n; uint32_t m = 0; while (lab[m] && m + cap + (cap ? 1u : 0u) < MCOLS) m++;
      int bad = m < ln || n > 12u || m < ln;
      printf("%s%s [%s](%u) = [%s](%u) -> shown label %u chars, value %u chars%s\n", bad ? "!! " : "   ", tag, lab, ln, v, n, m, cap, bad ? "  PROBLEM" : ""); } } }
int main(void) {
  ui_init();
  show("default");
  ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JO21AB12AB", 10);
  memcpy(P.name, "Mountain", 8); memcpy(P.comment, "UV-Beacon32 test comment", 25);
  S.imperial = 1; S.freq_i = 1;
  ub_zone_name_set(&S, 2, "ABCDEFGHIJKL");
  { Zone *z = ub_zone(&S, 2); z->set = 1; z->lat = 30000000; z->lon = 6000000; z->radius_i = 2; }
  { Zone *z = ub_zone(&S, 0); z->set = 1; z->lat = 30000000; z->lon = 6000000; z->radius_i = 3; }
  S.prof = 0;
  show("long");
  for (uint32_t imp = 0; imp < 2; imp++) { S.imperial = imp; for (uint32_t ri = 0; ri < 5; ri++) for (uint32_t z = 0; z < 4; z++) { Zone *q = ub_zone(&S, z); q->radius_i = ri; q->set = 1; } }
  S.imperial = 1; show("zr");

  return 0; }
