#include "ui_host.c"
int main(void) {
 ui_init();
 const Font *fonts[] = {&F0_BIG, &F0_MED, &F0_SML};
 for (unsigned f=0;f<3;f++) for(unsigned c=1;c<256;c++) {
  char s[2]={(char)c,0}; memset(FB,0,sizeof FB); text(fonts[f],0,0,s,0xffff,0x0000);
  for(unsigned y=0;y<fonts[f]->h;y++) fwrite(FB[y],sizeof(uint16_t),fonts[f]->w,stdout);
 }
 return 0;
}
