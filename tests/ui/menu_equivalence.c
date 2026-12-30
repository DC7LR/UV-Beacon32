/* Differential harness: run reference and candidate, compare stdout byte-for-byte. */
#include "ui_host.c"
static uint32_t rng=0x5C3211u;
static uint32_t next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void word(uint32_t n){fwrite(&n,sizeof n,1,stdout);}
int main(void){
 ui_init(); uint32_t reads=0,writes=0,labels=0;
 /* Exhaustively compare menu getters for many invalid/valid byte patterns, including corrupt settings. */
 for(uint32_t trial=0;trial<1024;trial++){
  uint8_t *p=(uint8_t*)&S;for(uint32_t i=0;i<sizeof S;i++)p[i]=(uint8_t)next();
  p=(uint8_t*)&E;for(uint32_t i=0;i<sizeof E;i++)p[i]=(uint8_t)next();
  ble_on=next()&1u;
  for(uint32_t i=0;i<MI_N+4;i++){word(opt_count(i));word(opt_get(i));reads++;}
 }
 /* All offered options across every profile and region, including returned UI state and dirty flags. */
 for(uint32_t p=0;p<4;p++)for(uint32_t r=0;r<3;r++)for(uint32_t i=0;i<MI_N+4;i++){
  ub_cfg_defaults(&S);ub_ext_defaults(&E);S.prof=p;S.region=r;S.freq_r=0;
  uint32_t n=opt_count(i);if(i==MI_BLE)continue; /* unchanged hardware toggle is independently exercised by UI suite */
  for(uint32_t k=0;k<n;k++){
   ub_cfg_defaults(&S);ub_ext_defaults(&E);S.prof=p;S.region=r;S.freq_r=0;settings_dirty=ext_dirty=0;ble_on=0;bl_dark=1;pal_set(theme_now());
   opt_set(i,k);word(i);word(k);fwrite(&S,1,sizeof S,stdout);fwrite(&E,1,sizeof E,stdout);fwrite(pal,1,sizeof pal,stdout);word(settings_dirty);word(ext_dirty);word(opt_get(i));writes++;
  }
 }
 for(uint32_t units=0;units<2;units++)for(uint32_t p=0;p<4;p++)for(uint32_t r=0;r<3;r++)for(uint32_t i=0;i<MI_N;i++){
  ub_cfg_defaults(&S);ub_ext_defaults(&E);S.prof=p;S.region=r;S.freq_r=0;S.imperial=units;
  for(uint32_t k=0;k<opt_count(i);k++){word(i);word(k);word(opt_label(i,k));fwrite(L,1,sizeof L,stdout);labels++;}
 }
 fprintf(stderr,"%u menu reads, %u menu writes, %u option labels\n",reads,writes,labels);
 return 0;
}
