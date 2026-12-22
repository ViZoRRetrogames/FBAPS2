# genera konamirun.inc: todas las instrucciones de la CPU Konami en una sola funcion
import re
import os
H=os.path.dirname(os.path.abspath(__file__))
d=H+'/../../core/src/cpu/konami/'
t=open(d+'konamtbl.c').read(); src=open(d+'konami.cpp').read()
def tab(n):
    b=re.search(r'konami_%s\[0x100\]\)\(void\) = \{(.*?)\};'%n,t,re.S).group(1); b=re.sub(r'/\*.*?\*/','',b,flags=re.S)
    r=re.findall(r'\w+',b); assert len(r)==256,(n,len(r)); return r
M,I,D,E=[tab(x) for x in ('main','indexed','direct','extended')]
cy=re.search(r'cycles1\[\] =\s*\{(.*?)\};',src,re.S).group(1); cy=[int(x) for x in re.findall(r'\d+',re.sub(r'/\*.*?\*/','',cy))]; assert len(cy)==256
o=['/* Generado por simps2/genkon.py a partir de konamtbl.c: no editar a mano */']
import json,os
F=H+'/kfreq.json'
fq=json.load(open(F)) if os.path.exists(F) else None	# uso real de cada instruccion: las raras van aparte, fuera de la cache
labs={}
def lab(p,T,i):
    k=(p,T[i],cy[i]); return '%s_%s_%d'%k
def table(n,p,T):
    o.append('	static const void *const %s[256] = {'%n)
    for i in range(0,256,8): o.append('		'+', '.join('&&'+lab(p,T,j) for j in range(i,i+8))+',')
    o.append('	};')
table('tMain','m',M); table('tIdx','i',I); table('tDir','d',D); table('tExt','e',E)
o.append('	const void *const *tm = tMain; __asm__ __volatile__("" : "+r"(tm));	/* tabla siempre en un registro */')
o.append('	KDISPATCH();')
seen=set()
cold={}
for t,(p,T) in enumerate((('m',M),('i',I),('d',D),('e',E))):
    for i in range(256): cold[lab(p,T,i)]=cold.get(lab(p,T,i),0)+(fq[t][i] if fq else 1e9)
tot=sum(fq[0]) if fq else 1
for p,T in (('m',M),('i',I),('d',D),('e',E)):
    for i in range(256):
        l=lab(p,T,i)
        if l in seen: continue
        seen.add(l)
        C=' __attribute__((cold));' if cold[l]<tot*0.0004 else ''
        if T[i]=='opcode2': o.append('%s:%s goto postbyte;'%(l,C)) if p=='m' else o.append('%s:%s KNEXT(%d);'%(l,C,cy[i]))
        else: o.append('%s:%s %s(); KNEXT(%d);'%(l,C,T[i],cy[i]))
open(d+'konamirun.inc','w').write('\n'.join(o)+'\n'); print(len(seen),'etiquetas,',sum('cold' in q for q in o),'raras')
