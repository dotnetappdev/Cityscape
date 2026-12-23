import numpy as np
from scipy.signal import butter,sosfilt,fftconvolve
SR=44100; BAR=2.5; N=int(SR*(72.5+0.5)); rng=np.random.default_rng(4); L=np.zeros((N,2)); wet=np.zeros((N,2))
f=lambda m:440*2**((m-69)/12)
def lp(x,c,o=2): return sosfilt(butter(o,c,fs=SR,output='sos'),x,axis=0)
def hp(x,c,o=2): return sosfilt(butter(o,c,'high',fs=SR,output='sos'),x,axis=0)
def put(x,t,g=1,pan=0,send=.3):
    i=int(t*SR); 
    if x.ndim==1: a=(pan+1)*np.pi/4; x=np.stack([x*np.cos(a),x*np.sin(a)],1)*1.2
    n=min(len(x),N-i)
    if n<=0: return
    L[i:i+n]+=x[:n]*g; wet[i:i+n]+=x[:n]*g*send
def piano(m,d=3.0,v=1):
    t=np.arange(int(d*SR))/SR; F=f(m); y=0
    for k in range(1,11):
        fk=F*k*np.sqrt(1+.0004*k*k)
        if fk>9000: break
        y=y+np.sin(2*np.pi*fk*t)*np.exp(-t*(0.9+0.55*k)*(F/260)**.4)*(1/k**(1.5-.35*v))
    y+=lp(rng.standard_normal(len(t)),1200)*np.exp(-t*60)*.15
    return y*np.minimum(1,t/.004)*np.minimum(1,(d-t)/.2)*v*.35
def strings(m,d,v=1,bright=1800,att=.35):
    t=np.arange(int((d+.6)*SR))/SR; y=np.zeros((len(t),2))
    for k in range(7):
        det=(k-3)*.045+rng.normal(0,.01); ph=(f(m+det)*t+.0015*np.sin(2*np.pi*(4.8+.2*k)*t+k)*f(m)/40+rng.random())%1; s=2*ph-1; a=(k/6)*np.pi/2; y[:,0]+=s*np.cos(a); y[:,1]+=s*np.sin(a)
    y=lp(y,bright,2); e=np.minimum(1,t/att)*np.clip((d+.6-t)/.6,0,1); return y*e[:,None]*v*.07
def short(m,v=1):   # a bowed ostinato note
    t=np.arange(int(.3*SR))/SR; y=sum(2*((f(m+q)*t+rng.random())%1)-1 for q in(-.05,0,.06)); return lp(y,2600)*np.minimum(1,t/.008)*np.exp(-t*11)*v*.16
def bass(m,d,v=1):
    t=np.arange(int(d*SR))/SR; y=np.sin(2*np.pi*f(m)*t)+.35*lp(2*((f(m)*t)%1)-1,500); return y*np.minimum(1,t/.01)*np.clip((d-t)/.08,0,1)*v*.24
def taiko(v=1,p=62):
    t=np.arange(int(1.1*SR))/SR; ph=2*np.pi*np.cumsum(p*(1+1.4*np.exp(-t*28)))/SR; return (np.sin(ph)*np.exp(-t*5)+lp(rng.standard_normal(len(t)),1500)*np.exp(-t*38)*.6)*v*.75
def snap(v=1):
    t=np.arange(int(.35*SR))/SR; return hp(rng.standard_normal(len(t)),900)*np.exp(-t*17)*v*.16+np.sin(2*np.pi*190*t)*np.exp(-t*24)*v*.2
def hat(v=1):
    t=np.arange(int(.07*SR))/SR; return hp(rng.standard_normal(len(t)),7000)*np.exp(-t*70)*v*.09
def crash(v=1,d=3):
    t=np.arange(int(d*SR))/SR; return hp(rng.standard_normal((len(t),2)),4200)*np.exp(-t*1.7)[:,None]*v*.13
def swell(d,v=1):
    t=np.arange(int(d*SR))/SR; return hp(rng.standard_normal((len(t),2)),2500)*((t/d)**3)[:,None]*v*.13
def boom(v=1):
    t=np.arange(int(2.6*SR))/SR; return np.sin(2*np.pi*np.cumsum(34+34*np.exp(-t*5))/SR)*np.exp(-t*1.7)*v*.8
def brass(m,d,v=1):
    t=np.arange(int((d+.25)*SR))/SR; y=sum(2*((f(m+q)*t+rng.random())%1)-1 for q in(-.06,.0,.07)); cut=lp(y,900)*.6+lp(y,2600)*.4*np.minimum(1,t/.25); return cut*np.minimum(1,t/.06)*np.clip((d+.25-t)/.25,0,1)*v*.11
# D minor to F: Dm Bb F C
CH={'Dm':(38,[62,65,69]),'Bb':(34,[58,62,65]),'F':(41,[60,65,69]),'C':(36,[60,64,67]),'Gm':(43,[58,62,67]),'A':(33,[57,61,64]),'D':(38,[62,66,69])}
seq=['Dm','Dm','Dm','Bb','F','C','C','Dm','Bb','F','C','Dm','Bb','F','C','Bb','F','C','Dm','A','Bb','F','Gm','C','Dm','Bb','F','C','D']
seq[25]='Bb'; b=BAR/4
mel={0:[(0,69,2),(2,65,2)],1:[(0,69,2),(2,74,2)]}
theme=[[(0,69,1.5),(1.5,70,.5),(2,69,1),(3,65,1)],[(0,65,2),(2,62,1),(3,65,1)],[(0,67,.5),(.5,69,1.5),(2,72,2)],[(0,71,.0),(0,67,3),(3,64,1)]]
for i,c in enumerate(seq):
    T=i*BAR; r,ch=CH[c]
    full=7<=i<=17 or i>=24
    # pad
    lvl=.55 if i<2 else .5+.08*(i-2) if i<7 else 1.0 if full else .55 if i in(20,21) else .8+.15*(i-22) if i in(22,23) else .9
    for m in ch: put(strings(m,BAR,lvl,900 if i<2 or i in(20,21) else 1700+1000*full),T,1,0,.45)
    put(strings(r+12,BAR,lvl*.9,700),T,1,0,.3)
    if full: 
        for m in ch[1:]: put(strings(m+12,BAR,.55,3200),T,1,0,.5)
    # piano
    if i<2 or i in(20,21):
        for q,m,d in (mel[i] if i<2 else theme[(i-20)]): put(piano(m,3.2,.9),T+q*b,1,.1,.6)
        put(piano(r+12,3.2,.6),T,1,-.2,.6)
    # ostinato
    if 2<=i<=19 or 22<=i<=27:
        v=.35+.11*(i-2) if i<7 else .9; v=.55+.3*(i-22) if i in(22,23) else v
        pat=[ch[0],ch[1],ch[2],ch[1],ch[0]+12,ch[2],ch[1],ch[2]]
        for q in range(8): put(short(pat[q],v*(1.2 if q%4==0 else .85)),T+q*b/2,1,.35*(-1)**q,.25)
    # bass
    if full or i in(18,19):
        for q in (0,1.5,2,3,3.5): put(bass(r,b*.48 if q%1 else b*.9),T+q*b,1,0,0)
    # drums
    if 2<=i<7:
        put(taiko(.5+.08*i),T,1,0,.35)
        if i>3: put(taiko(.45),T+2.5*b,1,.2,.35)
        if i>4: put(taiko(.4,80),T+3*b,1,-.2,.35)
    if i==6:
        for q in range(8): put(taiko(.3+.08*q,80),T+2*b+q*b/4,.8,.2*(-1)**q,.3)
    if full and i<28:
        for q in (0,1.5,2.5): put(taiko(1 if q==0 else .75),T+q*b,1,0,.2)
        light=i in(10,11)
        if not light:
            for q in (1,3): put(snap(1),T+q*b,1,0,.35)
        for q in range(8): put(hat(1 if q%2 else .6),T+q*b/2,1,.3,.05)
    if full and i<28:
        for q,m,d in theme[(i-7)%4 if i<18 else (i-24)%4]:
            if d: put(brass(m-(0 if c in('Dm','F','Bb') else 0),d*b*.95,1.0),T+q*b,1,-.1,.45); put(strings(m+12,d*b*.9,.8,3600,.12),T+q*b,1,0,.5)
    if i in(18,19):
        put(boom(1),T,1,0,.4)
        for q in (0,.75,1.5,2,2.75,3.5): put(taiko(.95,55),T+q*b,1,0,.3)
        for m in(ch[0]-12,ch[2]-12): put(brass(m,BAR*.4,1.3),T,1,0,.5)
    if i in(22,23):
        for q in range(4*(i-21)): put(taiko(.35+.4*(i-22)+.03*q,70),T+q*BAR/(4*(i-21)),.8,0,.3)
for i in(7,15,24,26): put(boom(.9),i*BAR,1,0,.4); put(crash(1),i*BAR,1,0,.4)
for i,d in((7,2.5),(18,1.2),(24,4),(26,1.2)): put(swell(d,1.3),i*BAR-d,1,0,.3)
# last chord
for m in(38,50,57,62,66,69,74): put(piano(m,5.5,.7),28*BAR-0.0,.8,0,.7)
# reverb
n=int(2.8*SR); ir=rng.standard_normal((n,2))*np.exp(-np.arange(n)/SR*2.3)[:,None]; ir=lp(hp(ir,200),5200); ir/=np.sqrt((ir**2).sum(0))
rev=np.stack([fftconvolve(wet[:,k],ir[:,k])[:N] for k in(0,1)],1)
y=hp(L+rev*.85,28); y=y[:int(72.5*SR)]; t=np.arange(len(y))/SR; y*=np.clip((72.4-t)/1.6,0,1)[:,None]*np.minimum(1,t/.05)[:,None]
y=np.tanh(y/np.percentile(np.abs(y),99.7)*.95)*.9
y.astype('<f4').tofile('/tmp/tr/music.f32')
e=[np.sqrt((y[int(i*BAR*SR):int((i+1)*BAR*SR)]**2).mean()) for i in range(29)]; print(' '.join('%.2f'%v for v in e))
