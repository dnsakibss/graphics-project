"""The Corolla Fielder body as a smooth solid. x = half width, y = up, z = forward, metres."""
import numpy as np
from scipy.interpolate import PchipInterpolator as PC
def C(*p): p=np.array(p); f=PC(p[:,0],p[:,1],extrapolate=False); lo,hi=p[0],p[-1]; return lambda t:np.where(t<lo[0],lo[1],np.where(t>hi[0],hi[1],f(np.clip(t,lo[0],hi[0]))))
def smax(a,b,k): h=np.clip(.5+.5*(a-b)/k,0,1); return b+(a-b)*h+k*h*(1-h)
def smin(a,b,k): return -smax(-a,-b,k)
hood=C((.6,1.035),(1.0,1.02),(1.3,.985),(1.6,.925),(1.85,.855),(2.05,.775),(2.12,.735),(2.2,.66))
belt=C((-2.1,1.07),(-1.66,1.045),(-1.18,1.022),(-.2,.985),(.86,.918),(1.1,.90))
sideP=C((.16,.755),(.21,.795),(.27,.812),(.34,.818),(.45,.828),(.58,.8425),(.70,.8475),(.79,.843),(.87,.822),(.93,.795),(1.0,.757),(1.1,.70))
zf0=C((.14,2.04),(.20,2.10),(.27,2.16),(.36,2.195),(.46,2.20),(.55,2.19),(.62,2.178),(.70,2.16),(.76,2.115),(.84,2.03),(1,1.8))
zr0=C((.16,-1.98),(.22,-2.11),(.30,-2.185),(.42,-2.228),(.49,-2.228),(.555,-2.19),(.62,-2.20),(.75,-2.195),(.86,-2.17),(.95,-2.135),(1.0,-2.105),(1.37,-1.895),(1.5,-1.82))
roofc=C((-2.05,1.40),(-1.85,1.425),(-1.4,1.455),(-.7,1.475),(-.2,1.468),(.2,1.435),(.5,1.392),(.8,1.31))
hbase=C((-2.1,.72),(-1.66,.707),(-1.18,.748),(-.2,.760),(.4,.742),(.86,.708),(1.2,.66))
def plan(z): return .035*np.clip((z-1.0)/1.0,0,2)**2 + .03*np.clip((-1.35-z)/.8,0,2)**2
def rad(y,z,c): return np.hypot(y-.305,z-c)
WR=.352
def lower(x,y,z):
    r1,r2=rad(y,z,1.30),rad(y,z,-1.30)
    fl=.016*np.exp(-((r1-WR-.015)/.045)**2)+.018*np.exp(-((r2-WR-.015)/.045)**2)
    side=x-(sideP(y)-plan(z)+fl*(y>.2))
    drop=.085*(np.clip(x,0,1)/.755)**3
    top=np.where(z>.95,0,1)
    yt=np.where(z>1.0,hood(z)-drop,0); b=belt(z)+.012; w=np.clip((z-.75)/.45,0,1); w=w*w*(3-2*w)
    yt=(hood(z)-drop)*w+(1-w)*b
    dn=np.sqrt(1+.12)
    t=(y-yt)*.95
    zf=zf0(y)-.05*(x/.5)**2-.40*np.clip((x-.50)/.3,0,2)**2.2
    q=np.clip((.50-x)/.09,0,1);w=np.clip((.66-y)/.05,0,1)*np.clip((y-.24)/.06,0,1);zf=zf+.022*q*q*(3-2*q)*w
    f=(z-zf)*.93
    zr=zr0(y)+.045*(x/.65)**2+2.0*np.clip(x-.62,0,1)**2
    r=(zr-z)*.96
    t2=np.clip((np.abs(z)-1.6)/.6,0,1);b=.185+.03*t2*t2*(3-2*t2)-y
    d=smax(side,t,.075)
    d=smax(d,f,.05); d=smax(d,r,.05); d=smax(d,b,.045)
    return d
def house(x,y,z):
    h=np.clip(y-belt(z),-.2,.8); s=(x-(hbase(z)-.30*h-.36*h*np.abs(h)))*.9
    t=y-(roofc(z)-.05*(x/.58)**2.6)
    ws=(z-(1.335-2.2*(y-1.0)-.38*x*x))*.42
    zr=zr0(y)+.045*(x/.65)**2+2.0*np.clip(x-.60,0,1)**2
    r=(zr-z)*.87
    d=smax(s,t,.075); d=smax(d,ws,.055); d=smax(d,r,.06)
    return smax(d,.7-y,.02)
def spoiler(x,y,z):
    yr=roofc(np.maximum(z,-1.9))-.05*(x/.58)**2.6+.004; e=-1.945+.09*(x/.56)**2
    d=smax(y-yr,yr-.034+.10*np.clip(-1.80-z,0,1)*0-y,.012); d=smax(d,(e-z),.02); d=smax(d,z+1.70,.02); return smax(d,x-.565,.03)
def body(x,y,z):
    x=np.abs(x)
    a,h=lower(x,y,z),house(x,y,z)
    d=smin(a,h,.022); d=smin(d,spoiler(x,y,z),.012)
    return d
def project(v,k=4):
    e=1e-4
    def grad(p): return np.stack([(body(*(p+d).T)-body(*(p-d).T))/(2*e) for d in np.eye(3)*e],1)
    for _ in range(k):
        g=grad(v);v=v-np.clip(body(*v.T),-.02,.02)[:,None]*g/np.maximum((g*g).sum(1),.2)[:,None]
    g=grad(v);return v,g/np.linalg.norm(g,axis=1)[:,None]
def half(step,tris):
    import bpy
    v,n,f=solid(step);v[:,0]=np.where(np.abs(v[:,0])<step*.45,0,v[:,0]);m=v[f][:,:,0];f=f[m.max(1)>1e-6];v[:,0]=np.maximum(v[:,0],0)
    bpy.ops.wm.read_factory_settings(use_empty=True);me=bpy.data.meshes.new('b');u,i=np.unique(f,return_inverse=True);me.from_pydata(v[u].tolist(),[],i.reshape(-1,3).tolist());o=bpy.data.objects.new('b',me);bpy.context.scene.collection.objects.link(o)
    d=o.modifiers.new('d','DECIMATE');d.ratio=min(1,tris/len(f));e=o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    v=np.empty(len(e.vertices)*3);e.vertices.foreach_get('co',v);v=v.reshape(-1,3);e.calc_loop_triangles();f=np.array([t.vertices for t in e.loop_triangles])
    seam=v[:,0]<2e-3;w,n=project(v.copy());w[seam,0]=0;n[seam,0]=0;n/=np.linalg.norm(n,axis=1)[:,None]
    bad=np.linalg.norm(w-v,axis=1)>.02;w[bad]=v[bad]
    a,b,c=w[f[:,0]],w[f[:,1]],w[f[:,2]]
    if (np.cross(b-a,c-a)*n[f[:,0]]).sum(1).mean()<0:f=f[:,::-1]
    return w,n,f
def solid(step):
    from skimage.measure import marching_cubes
    xs=np.arange(-step*2,.92,step);ys=np.arange(.10,1.56,step);zs=np.arange(-2.34,2.32,step)
    X,Y,Z=np.meshgrid(xs,ys,zs,indexing='ij');V=body(X,Y,Z)
    v,f,_,_=marching_cubes(V,0,spacing=(step,)*3);v+=[xs[0],ys[0],zs[0]]
    e=1e-4
    def grad(p): return np.stack([(body(*(p+d).T)-body(*(p-d).T))/(2*e) for d in np.eye(3)*e],1)
    for _ in range(4):
        g=grad(v);v=v-np.clip(body(*v.T),-.02,.02)[:,None]*g/np.maximum((g*g).sum(1),.2)[:,None]
    g=grad(v);n=g/np.linalg.norm(g,axis=1)[:,None]
    a,b,c=v[f[:,0]],v[f[:,1]],v[f[:,2]]
    if (np.cross(b-a,c-a)*n[f[:,0]]).sum(1).mean()<0:f=f[:,::-1]
    return v,n,f
