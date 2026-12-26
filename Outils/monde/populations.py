# Monde calculé (prototype, 26 déc. 2026) : mesure les populations d'étoiles de DR4 dans ciel.bin et écrit pop.h.
# Usage : python3 -I Outils/monde/populations.py Donnees/ciel.bin sortie/pop.h
import sys, os
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import apercu, preparer_donnees as pd
c = apercu.lire(sys.argv[1]); et = apercu.decoder_v3(c['v3']); k = et['k']; ok = (k >> 31) == 0
p = et['p'][ok].astype(np.float64); M = ((k & 0xFFFF)/1000. - 20.).astype(np.float32)[ok]; bv = (((k >> 16) & 0xFF)/255*2.4 - 0.4).astype(np.float32)[ok]
r=np.hypot(p[:,0],p[:,1]); az=np.abs(p[:,2]); d=np.sqrt(r*r+az*az)
bords=np.arange(-8,17.01,.5); nb=len(bords)-1
jeune=(bv<0.30)&(M<3.0)&(M>-9)|(M<-3.5)
def dens(sel,vol_de_M):
    out=np.zeros(nb)
    for i in range(nb):
        R,Z=vol_de_M(bords[i]); s=sel&(M>=bords[i])&(M<bords[i+1])&(r<R)&(az<Z); out[i]=s.sum()/(np.pi*R*R*2*Z)
    return out
vol=lambda m:(500.,60.) if m<3.5 else (200.,60.) if m<6 else (80.,50.) if m<8.5 else (35.,30.) if m<11 else (18.,15.)
dj=dens(jeune,vol); dv=dens(~jeune,vol)
f=np.array(pd.fonction_luminosite_r23()[0]); rho=pd.fonction_luminosite_r23()[1]; print('table r23 rho',rho,f.shape)
# epaisse : z de 1000 a 1800, ramenee a z=0 par exp(-z/900), rapportee a la vieille
s=(az>1000)&(az<1800)&(r<900); 
h=np.array([((M>=bords[i])&(M<bords[i+1])&s).sum() for i in range(nb)])/(np.pi*900**2*1600)/np.exp(-1370/900.)
print('M   jeune     vieille   epaisse(z=0)'); 
for i in range(0,nb,3): print('%5.1f %.2e %.2e %.2e'%(bords[i],dj[i],dv[i],h[i]))
def coul(sel):
    q=np.zeros((nb,8),np.uint8)
    for i in range(nb):
        s=sel&(M>=bords[i])&(M<bords[i+1])
        if s.sum()>=8: q[i]=np.clip((np.percentile(bv[s],np.arange(6.25,100,12.5))+.4)/2.4*255,0,255)
        elif i: q[i]=q[i-1]
    for i in range(nb-2,-1,-1):
        if q[i].sum()==0: q[i]=q[i+1]
    return q
pr=d<600
cj=coul(jeune&pr); cv=coul(~jeune&pr); ce=coul((az>900)&(r<900)&(M<9)); 
# hauteurs d'echelle par tranche
for nom,s in (('jeune',jeune&(M<1.5)),('F 2.5-4',~jeune&(M>2.5)&(M<4)),('G 4-5',~jeune&(M>4)&(M<5)),('geantes',~jeune&(M<1.5))):
    c=s&(r<500); hh,_=np.histogram(az[c],np.arange(0,1001,50)); x=np.arange(25,1000,50); g=hh>0; print(nom,'h(pc) 0-300: %.0f ; 300-900: %.0f'%(-1/np.polyfit(x[g&(x<300)],np.log(hh[g&(x<300)]),1)[0],-1/np.polyfit(x[g&(x>300)],np.log(hh[g&(x>300)]),1)[0]))
# grumeaux : etoiles jeunes dans des cubes de 100, 200, 400 pc (disque |z|<100, r<1500) : variance / moyenne - 1
for nom,s in (('jeunes M<0',jeune&(M<0)),('vieilles M 0-2',~jeune&(M>0)&(M<2))):
    for c in (25,50,100,200,400):
        t=s&(np.abs(p[:,0])<1200)&(np.abs(p[:,1])<1200)&(az<100); H,_=np.histogramdd(p[t][:,:2],bins=[np.arange(-1200,1201,c)]*2); H=H.ravel(); m=H.mean(); print(nom,c,'pc : moyenne %.2f, ecart relatif propre %.2f'%(m,np.sqrt(max(H.var()-m,0))/m))
# ---- la table
b=bords; z=dict(cj=cj,cv=cv,ce=ce)
phi=[(8,.0035),(9,.0042),(10,.0065),(11,.0085),(12,.0095),(13,.0085),(14,.0070),(15,.0060),(17,.0045)]   # par magnitude ; naines rouges : littérature (r23)
for i in range(nb):
    m=b[i]+.25
    if m>8: dv[i]=max(dv[i],np.interp(m,[a for a,_ in phi],[c for _,c in phi])*.5)
    if dj[i]==0 and m<-5: dj[i]=2e-9*10**(.25*(m+8))
de=dv*.06*np.where(b[:-1]<3.2,.35,1)       # epaisse : vieille, 6 %, tournant vers M = 3,5
s='/* fabrique par populations.py : densites (etoiles/pc3) cumulees par demi-magnitude de -8 a 17, trois populations ; couleurs : 8 quantiles */\n#define NBM %d\n'%nb
for n,d in (('jeune',dj),('vieille',dv),('epaisse',de)):
    c=np.concatenate([[0],np.cumsum(d)]); s+='static const float cum_%s[NBM + 1] = {%s};\n'%(n,', '.join('%.4g%s'%(x,'f' if '.' in '%.4g'%x or 'e' in '%.4g'%x else '.f') for x in c))
for n in ('cj','cv','ce'): s+='static const u8 %s[NBM][8] = {%s};\n'%(n,', '.join('{'+','.join(map(str,q))+'}' for q in z[n]))
open(sys.argv[2],'w').write(s); print(len(s),'octets de texte ;',nb*3*4+nb*24,'octets en memoire'); print('total local /pc3',dj.sum()+dv.sum()+de.sum())
