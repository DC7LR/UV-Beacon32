# copies firmware/ to tools/hostsrc for the host renderer: inline asm removed, LCD/flash/delay drivers replaced by the emulator in render.c

import re, os, shutil
base=os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
src=os.path.join(base,'firmware'); dst=os.path.join(base,'tools','hostsrc')
if os.path.exists(dst): shutil.rmtree(dst)
shutil.copytree(src, dst, ignore=shutil.ignore_patterns('*.bin','*.elf','*.o'))
for root,_,fs in os.walk(dst):
    for f in fs:
        if f.endswith(('.c','.h')):
            p=os.path.join(root,f); s=open(p,errors='replace').read()
            s=re.sub(r'__asm__\s+volatile\s*\("[^"]*"(\s*"[^"]*")*\s*(:[^;]*)?\);',';',s)
            s=re.sub(r'__asm__\s*\([^;]*\);',';',s)
            open(p,'w').write(s)
p=dst+'/wx_hw.h'; s=open(p).read()
for sig,nm in [('static void lcd_cmd(uint32_t c)','lcd_cmd'),('static void lcd_data(uint32_t d)','lcd_data'),('static void wr_byte(uint32_t b)','wr_byte'),('static void delay_ms(uint32_t ms)','delay_ms'),('static void xf_read(uint32_t addr, uint8_t *to, uint32_t n)','xf_read'),('static uint32_t xf_wake(void)','xf_wake')]:
    assert sig in s, sig
    s=s.replace(sig, sig+';\n'+sig.replace(nm+'(',nm+'_hw('),1)
open(p,'w').write(s)
print('ok')
