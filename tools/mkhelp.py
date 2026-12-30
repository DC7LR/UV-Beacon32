#!/usr/bin/env python3
"""UV-Beacon32 v0.52.0: pack the help and key-guide texts of firmware/ub32.c into firmware/ub_help.h.

The readable tables (mi_help, cat_help, keys_title, keys_pg) stay in ub32.c inside #ifdef UB_HOST so they
can be read, edited and checked; the radio only carries the packed copy. Packing is byte-pair encoding:
codes 0x87..0xFF, then 0x01..0x1F and 0x7F (up to 153 rules), each stand for a pair of codes; 0x80..0x86 pass through directly
as German umlauts (ä ö ü Ä Ö Ü ß). Strings follow each other with a 0 byte after each one.
hz_put() in ub32.c unpacks string k into the line buffer; tests/ui/test_ui.c compares every string."""
import re, sys, collections, os, subprocess
here = os.path.dirname(os.path.abspath(__file__))
src_p = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'firmware', 'ub32.c')
out_p = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(src_p), 'ub_help.h')
src = open(src_p).read()
HZ_BASE = 0x87  # 135: 0x80..0x86 reserved for DE umlauts
RULE_CODES = list(range(HZ_BASE,256))+list(range(1,32))+[127]
def block(start, de=False):
    a = src.index(start)
    if de and src.find(start, a+len(start)) >= 0: a = src.index(start, a+len(start))
    b = src.index('};', a)
    return src[a:b]
def decode_c(s):
    out = []
    i = 0
    while i < len(s):
        if s[i] == '\\' and i + 3 < len(s) and s[i + 1] == 'x':
            b = int(s[i + 2:i + 4], 16)
            assert 0x80 <= b <= 0x86, f"unsupported escape \\x{b:02x} in {s!r}"
            out.append(b); i += 4
        elif s[i] == '\\' and i + 3 < len(s) and all(c in '01234567' for c in s[i+1:i+4]):
            b=int(s[i+1:i+4],8); assert 0x80 <= b <= 0x86; out.append(b); i+=4
        else:
            b = ord(s[i])
            assert 32 <= b < 127 and s[i] != '\\', f"bad char {s[i]!r} in {s!r}"
            out.append(b); i += 1
    if len(out) > 30: raise ValueError(f"string too long ({len(out)}): {s!r}")
    return out
def strs(blk):
    return re.findall(r'"((?:[^"\\]|\\.)*)"', blk.split('=', 1)[1])
def tables(de):
    mi = strs(block('static const char *const mi_help[MI_N][2] = {',de))
    cat = strs(block('static const char *const cat_help[6][2] = {',de))
    kt = strs(block('static const char *const keys_title[',de))
    kb = block('static const KeyRow keys_pg[',de)
    kb = kb[kb.index('=') + 1:]
    pages = []
    for pg in re.findall(r'\{\s*((?:\{\s*(?:"(?:[^"\\]|\\.)*"|0)\s*,\s*(?:"(?:[^"\\]|\\.)*"|0)\s*\}\s*,?\s*)+)\}', kb):
        rows = re.findall(r'\{\s*("(?:[^"\\]|\\.)*"|0)\s*,\s*("(?:[^"\\]|\\.)*"|0)\s*\}', pg)
        pages.append([(a[1:-1], b[1:-1]) for a, b in rows if a != '0'])
    assert len(pages) == len(kt), (len(pages), len(kt))
    return mi,cat,kt,pages
def labels(de):
    fw = os.path.dirname(os.path.abspath(src_p))
    version = re.search(r'^#define UB_VER ("[^"\n]*")', open(os.path.join(fw,'ub32_a.h')).read(), re.M)[1]
    text = '#include "ub_lang.h"\n#define UB_VER ' + version + '\n' + block('static const char *const mi_lab[MI_N] = {',de) + '};\n'
    args = [os.environ.get('HOST_CC','cc'), '-E','-P','-x','c','-I',fw] + (['-DUB_LANG_DE=1'] if de else []) + ['-']
    expanded = subprocess.run(args,input=text,text=True,capture_output=True,check=True).stdout.split('=',1)[1]
    tokens = re.findall(r'"(?:[^"\\]|\\.)*"|,', expanded)
    results=[];cur=''
    for t in tokens:
        if t==',': results.append(cur);cur=''
        else: cur+=t[1:-1]
    results.append(cur)
    mi,_,_,_=tables(de)
    assert len(results)*2==len(mi),(len(results),len(mi))
    return results

def radio_strings(de):
    start=src.index('#ifdef UB_LANG_DE',src.index('static const char *const *const rf_nm'))
    end=src.index('#endif',start)
    branch=src[start:end].split('#else')[0 if de else 1]
    result=[]
    for name in ('reg_desc','r1_desc','r2_desc','r3_desc','ssid_nm'):
        m=re.search(r'static const char \*const '+name+r'\[[^=]+\=\s*\{([\s\S]*?)\};',branch)
        assert m,name
        for group in re.findall(r'(?:"(?:[^"\\]|\\.)*"\s*)+',m[1]):result.append(''.join(re.findall(r'"((?:[^"\\]|\\.)*)"',group)))
    assert len(result)==52,len(result)
    return result

def pack(labs,de):
    mi,cat,kt,pages=tables(de)
    extra=radio_strings(de); lab_count=len(labs);labs=labs+extra
    allstr=labs+mi+cat+kt+[x for p in pages for r in p for x in r]
    original=[decode_c(s) for s in allstr];seqs=[s[:] for s in original];rules=[]
    while len(rules)<len(RULE_CODES):
        c=collections.Counter()
        for s in seqs:
            for i in range(len(s)-1): c[(s[i],s[i+1])]+=1
        if not c: break
        pr,n=c.most_common(1)[0]
        if n<3: break
        code=RULE_CODES[len(rules)];rules.append(pr)
        for k,s in enumerate(seqs):
            o=[];i=0
            while i<len(s):
                if i<len(s)-1 and (s[i],s[i+1])==pr: o.append(code);i+=2
                else:o.append(s[i]);i+=1
            seqs[k]=o
    dat=[];lookup=dict(zip(RULE_CODES,rules))
    for idx,(s,ref) in enumerate(zip(seqs,original)):
        decoded=[];st=[];pos=0;prefix=3 if lab_count+36 <= idx < lab_count+52 else 0
        # Exact hz_into behaviour: read one packed byte only when the expansion stack is empty.
        while st or pos < len(s):
            if st: c=st.pop()
            else: c=s[pos];pos+=1
            if c in lookup:
                if len(st) > 14: raise ValueError(f"text {idx}: firmware stack exceeds 16 bytes")
                st.extend(reversed(lookup[c]))
            else: decoded.append(c)
            if len(decoded)+prefix > 30: raise ValueError(f"text {idx}: firmware line exceeds 30 bytes (incl. prefix)")
        if decoded != ref: raise ValueError(f"text {idx}: roundtrip mismatch")
        dat+=s+[0]
    raw=sum(len(s)+1 for s in original)
    print('mkhelp:',len(allstr),'strings,',raw,'->',len(dat)+2*len(rules),'bytes')
    out=['/* %d strings, %d bytes of text packed into %d + %d bytes */' % (len(allstr),raw,len(dat),2*len(rules)),
        '#define HZ_BASE %du'%HZ_BASE,'#define HZ_RADIO %du'%lab_count,'#define HZ_SSID %du'%(lab_count+36),'#define HZ_MI %du'%len(labs),'#define HZ_CAT %du'%(len(labs)+len(mi)),'#define HZ_KT %du'%(len(labs)+len(mi)+len(cat)),
        '#define HZ_KEY %du'%(len(labs)+len(mi)+len(cat)+len(kt)),'#define HZ_N %du'%len(allstr),'#define HZ_PAGES %du'%len(pages),
        'static const uint8_t hz_kn[%d] = { %s };'%(len(pages),', '.join(str(len(p)) for p in pages)), 'static const uint8_t hz_r[%d][2] = {'%len(rules)]
    for i in range(0,len(rules),12):out.append('    '+' '.join('{%d,%d},'%r for r in rules[i:i+12]))
    out.append('};');out.append('static const uint8_t hz_dat[%d] = {'%len(dat))
    for i in range(0,len(dat),24):out.append('    '+','.join(map(str,dat[i:i+24]))+',')
    out.append('};');return '\n'.join(out)+'\n'

txt='/* generated by tools/mkhelp.py - do not edit */\n#ifdef UB_LANG_DE\n'+pack(labels(True),True)+'#else\n'+pack(labels(False),False)+'#endif\n'
if not os.path.exists(out_p) or open(out_p).read()!=txt:open(out_p,'w').write(txt)
