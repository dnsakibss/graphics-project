"""Turns a soup into a car in game units, drops what nobody can see, tags the materials."""
import numpy as np,json,re,sys
from trimesh.ray.ray_pyembree import RayMeshIntersector
import trimesh
PM={c['id']:(c.get('paint') or {}).get('materials',[]) for c in json.load(open('/home/user/pedrosoandre/carros/cars.json'))['cars']}
CFG=json.load(open('/tmp/gt/cars.cfg'))
def rays(m,o,d):return m.intersects_first(o,d)
def load(n):
    c=CFG.get(n,{});z=np.load(f'/tmp/cb/{n}.npz',allow_pickle=False);P,N,C,M,O=[z[k].astype(float) if k in'PNC' else z[k] for k in 'PNCMO'];names=list(z['names']);objs=z['objs'];info=json.loads(str(z['info']))
    if 'yaw' in c:
        t=np.radians(c['yaw']);Ry=np.array([[np.cos(t),0,-np.sin(t)],[0,1,0],[np.sin(t),0,np.cos(t)]]);P=P@Ry;N=N@Ry
    paint=[i for i,x in enumerate(names) if (re.search(c['paint'],x,re.I) if 'paint' in c else x in PM[n] or any(re.sub(r'\.\d+$','',x)==re.sub(r'\.\d+$','',y) for y in PM[n]))]
    drop=np.zeros(len(P),bool)
    if 'drop' in c:drop|=np.array([bool(re.search(c['drop'],x,re.I)) for x in names])[M]
    if 'dropobj' in c:drop|=np.array([bool(re.search(c['dropobj'],x,re.I)) for x in objs])[O]
    ruled=np.array([any(re.search(q,x,re.I) for q,_ in c.get('mat',[])) for x in names])[M];a=C[...,3].mean(1);drop|=(a<.12)&~ruled
    ip=np.isin(M,paint)&~drop;Q=P[ip].reshape(-1,3);lo,hi=np.percentile(Q,.05,0),np.percentile(Q,99.95,0)
    if 'box' in c:lo,hi=np.array(c['box'][0],float),np.array(c['box'][1],float)
    s=hi-lo;ax=0 if s[0]>s[2] else 2;cen=(lo+hi)/2;ctr=P.mean(1);e=s*np.array([.06,.12,.06]);e[2-ax]=s[2-ax]*.16;e[1]=s[1]*.45
    keep=~drop&(np.abs(ctr-cen)<s/2+e).all(1)&(np.ptp(P,axis=1)<s*1.12+1e-9).all(1)
    P,N,C,M,O=P[keep],N[keep],C[keep],M[keep],O[keep]
    P=P-cen
    if ax==0:P=P[...,[2,1,0]]*[-1,1,1];N=N[...,[2,1,0]]*[-1,1,1]
    if c.get('flip'):P=P*[-1,1,-1];N=N*[-1,1,-1]
    k=c.get('len',4.4)/(np.ptp(P[...,2]));P=P*k;P[...,2]-=(P[...,2].max()+P[...,2].min())/2;P[...,1]-=np.percentile(P[...,1],.02) if 'gp' not in c else np.percentile(P[...,1],c['gp'])
    return P,N,C,M,O,names,objs,info,[names[i] for i in paint]
def visible(P,nd=140):
    T=trimesh.Trimesh(P.reshape(-1,3),np.arange(len(P)*3).reshape(-1,3),process=False);R=RayMeshIntersector(T)
    g=np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]);l=np.linalg.norm(g,axis=1);g/=l[:,None]+1e-15
    i=np.arange(nd)+.5;y=1-i/nd*1.12;ph=i*2.399963;r=np.sqrt(np.clip(1-y*y,0,1));D=np.c_[r*np.cos(ph),y,r*np.sin(ph)]
    pos=np.zeros(len(P));neg=np.zeros(len(P));rng=np.random.default_rng(1)
    for d in D:
        w=rng.dirichlet([1,1,1],len(P));o=(P*w[...,None]).sum(1);s=np.sign(g@d);s[s==0]=1
        hit=R.intersects_any(o+g*s[:,None]*4e-4,np.repeat([d],len(P),0));f=~hit*np.abs(g@d);pos+=f*(s>0);neg+=f*(s<0)
    return pos,neg,g
def preview(P,col,az,el=.22,wh=(520,330),R=None,n=None,span=5.6):
    if R is None:R=RayMeshIntersector(trimesh.Trimesh(P.reshape(-1,3),np.arange(len(P)*3).reshape(-1,3),process=False))
    d=np.array([np.sin(az)*np.cos(el),np.sin(el),np.cos(az)*np.cos(el)]);r=np.cross([0,1,0],d);r/=np.linalg.norm(r);u=np.cross(d,r);w,h=wh
    X,Y=np.meshgrid((np.arange(w)+.5)/w-.5,(.5-(np.arange(h)+.5)/h)*h/w);o=np.array([0,.75,0])+d*20+X.reshape(-1,1)*span*r+Y.reshape(-1,1)*span*u
    t,ray,loc=R.intersects_id(o,np.repeat([-d],len(o),0),multiple_hits=False,return_locations=True);im=np.full((w*h,3),.75)
    A,B,C_=P[t,0],P[t,1],P[t,2];bc=trimesh.triangles.points_to_barycentric(P[t],loc);nn=(n[t]*bc[...,None]).sum(1);nn/=np.linalg.norm(nn,axis=1)[:,None]+1e-9;nn*=np.sign(nn@d)[:,None]
    L=np.array([.4,.8,.45]);L=L/np.linalg.norm(L);dif=np.clip(nn@L,0,1);H=(L+d)/np.linalg.norm(L+d);sp=np.clip(nn@H,0,1)**40
    c=(col[t]*bc[...,None]).sum(1) if col.ndim==3 else col[t];im[ray]=c*(.35+.75*dif)[:,None]+.35*sp[:,None]
    return (np.clip(im,0,1)**(1/2.2)*255).astype(np.uint8).reshape(h,w,3)
if __name__=='__main__':
    from PIL import Image,ImageDraw
    for n in sys.argv[1:]:
        P,N,C,M,O,names,objs,info,pt=load(n);R=RayMeshIntersector(trimesh.Trimesh(P.reshape(-1,3),np.arange(len(P)*3).reshape(-1,3),process=False))
        im=np.hstack([preview(P,C[...,:3],a,R=R,n=N) for a in(.65,1.5708,np.pi+.65)]);im=Image.fromarray(im);w=np.ptp(P[...,0]);h=P[...,1].max();ImageDraw.Draw(im).text((5,5),f'{n} tris {len(P)} w {w:.2f} h {h:.2f} paint {pt[:3]}',fill=(0,0,0));im.save(f'/tmp/cb/{n}.png')
