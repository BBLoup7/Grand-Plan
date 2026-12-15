# Appends per-product specialist suppliers to suppliers.csv (between the markers).
import csv,sys,hashlib
root=sys.argv[1]
prods=[r for r in csv.reader(l for l in open(root+'/products.csv') if not l.startswith('#'))]
hdr=prods[0]; prods=prods[1:]
first=["North","Harbor","Prairie","Summit","Metro","Lakeside","Union","Golden","Pioneer","Maple","Cedar","Iron","Bright","True","Granite","Silver"]
kinds=[ # suffix, price, quality, lead, rel, excl, fee, free, b1o,b1d,b2o,b2d
 ("Bulk Imports",0.80,0.40,6,0.85,0.10,60,2000,1500,0.05,4000,0.10),
 ("Express",0.95,0.62,1,0.98,0.06,10,250,500,0.02,1500,0.04),
 ("Select",1.28,0.93,3,0.95,0.04,20,400,800,0.02,2000,0.03),
]
lines=[]
for p in prods:
    if p[5]!='1': continue
    t,pid,name=p[0],p[1],p[2]
    short=name.split(" (")[0]
    for i,k in enumerate(kinds):
        h=int(hashlib.md5((t+pid+str(i)).encode()).hexdigest(),16)
        nm=f"{first[h%len(first)]} {short} {k[0]}"
        lines.append([f"{t}_{pid}_{i}",nm,t]+[str(x) for x in k[1:]]+[pid])
src=open(root+'/suppliers.csv').read()
cut=src.find("# --- specialists")
if cut>=0: src=src[:cut]
if not src.endswith("\n"): src+="\n"
import io
buf=io.StringIO(); w=csv.writer(buf,lineterminator="\n")
for l in lines: w.writerow(l)
open(root+'/suppliers.csv','w').write(src+"# --- specialists (Tools/make_specialists.py): one product each\n"+buf.getvalue())
