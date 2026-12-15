import re,sys,bisect
m=open(sys.argv[1],encoding="latin1").read(); rows=[]
import re as _r
BASE=int(_r.search(r"Preferred load address is ([0-9a-f]+)",m).group(1),16)
for l in m.splitlines():
    p=l.split()
    if len(p)>=4 and re.fullmatch(r'[0-9a-f]{4}:[0-9a-f]{8}',p[0]) and re.fullmatch(r'[0-9a-f]{16}',p[2]): rows.append((int(p[2],16),p[1]))
rows.sort(); keys=[r[0] for r in rows]
for o in sys.argv[2:]:
    a=BASE+int(o,16); i=bisect.bisect_right(keys,a)-1; print(o, rows[i][1], '+', hex(a-rows[i][0]))
