# Soft, clean menu clicks made from scratch: shaped bursts, no held note (so nothing rings like a drum pad).
# Usage: python3 velvet.py
import numpy as np, wave, os
SR=48000; OUT=os.path.dirname(os.path.abspath(__file__))
def band(n,lo,hi,rng):      # noise in a smooth band
    f=np.fft.rfftfreq(n,1/SR); x=np.fft.rfft(rng.standard_normal(n))
    g=(f/lo)**2/(1+(f/lo)**2)/(1+(f/hi)**4); y=np.fft.irfft(x*g,n); return y
def env(n,a,d): t=np.arange(n)/SR; return (1-np.exp(-t/a))*np.exp(-t/d)
def norm(x): return x/np.sqrt(np.sum(x**2)+1e-12)
def tap(T,seed,b=1.0,body=1.0,g=1.0,ln=1.0):
    """b: brightness, body: weight, ln: length"""
    r=np.random.default_rng(seed); n=int(.12*SR); t=np.arange(n)/SR; x=np.zeros(n)
    x+=T['body']*body*norm(band(n,110,T['bfc']*b,r)*env(n,T.get('att',.0012),T['bd']*ln))         # weight
    # many tiny damped resonances, close together and gone in a few ms: wood and plastic, no single pitch
    m=np.zeros(n)
    for f in np.geomspace(T['mlo'],T['mhi'],16)*r.uniform(.94,1.06,16)*b:
        m+=r.uniform(.5,1)*(600/f)**.5*np.sin(2*np.pi*f*t+r.uniform(0,6.28))*np.exp(-t/(T['md']*ln*(700/f)**.35))
    x+=T['mid']*norm(m*(1-np.exp(-t/T.get('matt',.0006))))
    x+=T['tick']*norm(band(n,1500,T['tfc']*b,r)*env(n,.0004,.0022))                  # the soft contact
    i=int(.0045*SR); y=x.copy(); y[i:]+=T.get('dbl',.45)*x[:-i]                                    # keycap, then bottom
    y[-960:]*=np.linspace(1,0,960)**2
    return g*y/np.max(np.abs(y))
def mix(p):
    n=max(int(a*SR)+len(x) for a,x in p); o=np.zeros(n)
    for a,x in p: i=int(a*SR); o[i:i+len(x)]+=x
    return o
def save(p,x):
    with wave.open(p,'wb') as w: w.setnchannels(1);w.setsampwidth(2);w.setframerate(SR);w.writeframes((np.clip(x,-1,1)*32767).astype('<i2').tobytes())
SETS={  # velvet, with a slower, rounder start, less contact and less level
 'velvet-soft':    dict(body=1.0,bfc=300,bd=.015,mid=.42,mlo=230,mhi=850,md=.0070,tick=.035,tfc=2200,att=.0030,matt=.0022,dbl=.22,lvl=.62),
 'velvet-feather': dict(body=1.0,bfc=260,bd=.015,mid=.32,mlo=210,mhi=700,md=.0070,tick=.012,tfc=1800,att=.0055,matt=.0045,dbl=.10,lvl=.42),
}
for k,T in SETS.items():
    s={f'move{i+1}':tap(T,20+i,b=1.08,body=.7,g=.26,ln=.75) for i in range(4)}
    s['click']=mix([(0,tap(T,31,g=.52)),(.070,tap(T,32,b=1.12,body=.5,g=.15,ln=.6))])
    s['select']=mix([(0,tap(T,41,body=1.25,b=.95,g=.62,ln=1.25)),(.082,tap(T,42,b=1.15,body=.5,g=.22,ln=.7))])
    s['back']=tap(T,51,b=.72,body=1.2,g=.42,ln=1.1)
    s['saved']=mix([(0,tap(T,61,g=.34,ln=.8)),(.085,tap(T,62,g=.36,ln=.8)),(.19,tap(T,41,body=1.25,b=.95,g=.55,ln=1.25))])
    s['nope']=mix([(0,tap(T,71,b=.55,g=.36)),(.095,tap(T,72,b=.5,g=.30))])
    s['open']=mix([(0,tap(T,81,b=.85,g=.34)),(.060,tap(T,82,g=.46,ln=1.15))])
    for q in s: s[q]=s[q]*T['lvl']*(.80 if q in('select','saved','open','click') else 1)
    os.makedirs(f'{OUT}/{k}',exist_ok=True)
    for q in s: save(f'{OUT}/{k}/{q}.wav',s[q])
    seq=[];t=.2
    for j in range(8): seq.append((t,f'move{j%4+1}')); t+=.2
    for q in('click','select','back','saved','nope','open'):
        t+=.5
        for j in range(2): seq.append((t,q)); t+=.6
    t+=.6
    for q,g in(('m',.25),('m',.25),('m',.25),('click',.6),('m',.11),('m',.11),('m',.11),('m',.11),('m',.11),('m',.11),('m',.35),('select',.8),('back',.45),('back',.4)):
        seq.append((t,f'move{len(seq)%4+1}' if q=='m' else q)); t+=g
    y=mix([(t,s[q]) for t,q in seq]+[(t+.3,np.zeros(100))]); save(f'/tmp/kb/{k}.wav',y)
    for q in('move1','select','back'):
        x=s[q]; X=np.abs(np.fft.rfft(x,1<<16))**2; f=np.fft.rfftfreq(1<<16,1/SR); c=np.cumsum(x**2)/np.sum(x**2)
        print(k,q,'centroid',round((X*f).sum()/X.sum()),'flat-topped width(Hz) of top half:',round((X>X.max()/2).sum()*SR/(1<<16)),'95% in ms',round(np.argmax(c>.95)/48))
