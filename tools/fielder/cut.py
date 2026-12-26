import numpy as np, json, shapely
from shapely.geometry import Polygon,LineString
from scipy.interpolate import splprep,splev
cam=json.load(open('/tmp/fd/cam.json'))
def view(c,wh):
    yaw,pit,d,roll,lf,tx,ty=c;e=np.array([np.sin(yaw)*np.cos(pit),np.sin(pit),np.cos(yaw)*np.cos(pit)])*d
    f=-e/np.linalg.norm(e);r=np.cross(f,[0,1,0]);r/=np.linalg.norm(r);u=np.cross(r,f)
    return dict(eye=e+[0,.7,0],R=np.array([r,u,-f]),f=np.exp(lf),roll=roll,tx=tx,ty=ty,wh=wh)
F=view(cam['f'],(500,320));B=view(cam['r'],(638,480))
def proj(V,X):
    q=(X-V['eye'])@V['R'].T;u=V['f']*q[:,0]/-q[:,2];v=V['f']*q[:,1]/-q[:,2];c,s=np.cos(V['roll']),np.sin(V['roll'])
    return np.stack([V['wh'][0]/2-(u*c-v*s)+V['tx'],V['wh'][1]/2-(u*s+v*c)+V['ty']],1)
def ray(V,p):
    a=-(p[:,0]-V['wh'][0]/2-V['tx']);b=-(p[:,1]-V['wh'][1]/2-V['ty']);c,s=np.cos(V['roll']),np.sin(V['roll']);u=a*c+b*s;v=-a*s+b*c
    d=np.stack([u/V['f'],v/V['f'],-np.ones(len(u))],1)@V['R'];return d
class Side:  # orthographic views
    pass
def f4(p):return [(x/4+20,y/4+35) for x,y in p]
def r4(p):return [(x/4+65,y/4+110) for x,y in p]
def smooth(p,n=60,s=0,closed=True):
    p=np.array(p,float)
    if closed:p=np.vstack([p,p[:1]])
    t,_=splprep(p.T,s=s,per=closed,k=min(3,len(p)-1));return np.array(splev(np.linspace(0,1,n),t)).T
def corner(p,r=1.2):  # polygon with rounded corners
    q=Polygon(p).buffer(0);return q.buffer(-r,quad_segs=5).buffer(2*r,quad_segs=5).buffer(-r,quad_segs=5)
def soft(p,r=.22,k=2):  # rounds the corners of a traced outline
    p=np.array(p,float)
    for _ in range(k):
        q=np.roll(p,-1,0);p=np.stack([p+(q-p)*r,q-(q-p)*r],1).reshape(-1,2)
    return Polygon(p).buffer(0).simplify(.03)
def cut(mesh,V,poly,face=None):
    """splits triangles by a polygon drawn in the view; returns (outside mesh, inside mesh)"""
    v,n,f=mesh
    if V=='all':P=v[:,(2,1)];vis=v[f].mean(1)[:,0]>.45
    elif V in('side','front','rear','top'):
        ax={'side':(2,1),'front':(0,1),'rear':(0,1),'top':(2,0)}[V];P=v[:,ax]
        d={'side':[1,0,0],'front':[0,0,1],'rear':[0,0,-1],'top':[0,1,0]}[V];vis=(n[f]@np.array(d)).mean(1)>.12
    else:
        P=proj(V,v);c=v[f].mean(1);vis=((V['eye']-c)*n[f].mean(1)).sum(1)>0
    if face is not None:vis&=face(v[f].mean(1),n[f].mean(1))
    tri=P[f];lo=tri.min(1);hi=tri.max(1);b=poly.bounds
    near=vis&(hi[:,0]>=b[0])&(lo[:,0]<=b[2])&(hi[:,1]>=b[1])&(lo[:,1]<=b[3])
    idx=np.where(near)[0];T=shapely.polygons(tri[idx]);ok=shapely.is_valid(T)&(shapely.area(T)>1e-12);idx=idx[ok];T=T[ok]
    shapely.prepare(poly);inside=shapely.contains(poly,T);hit=shapely.intersects(poly,T)&~inside
    nv,nn,out,ins=[v],[n],[np.delete(f,idx[inside|hit],0)],[f[idx[inside]]];m=len(v)
    for k,t in zip(idx[hit],T[hit]):
        fv,fn=v[f[k]],n[f[k]]
        for g,dst in((t.difference(poly),out),(t.intersection(poly),ins)):
            for q in getattr(g,'geoms',[g]):
                if q.geom_type!='Polygon' or q.area<1e-9*max(t.area,1e-9):continue
                for w in shapely.constrained_delaunay_triangles(q).geoms:
                    p=np.array(w.exterior.coords)[:3]
                    A=np.array([[*tri[k][i],1] for i in range(3)]).T
                    if isinstance(V,str):bc=np.linalg.solve(A,np.c_[p,np.ones(3)].T).T
                    else:
                        N=np.cross(fv[1]-fv[0],fv[2]-fv[0]);D=ray(V,p);X=V['eye']+D*(((fv[0]-V['eye'])@N)/(D@N))[:,None]
                        M=np.c_[fv.T];bc=np.linalg.lstsq(np.vstack([fv.T,np.ones(3)]),np.vstack([X.T,np.ones(3)]),rcond=None)[0].T
                    x=bc@fv;y=bc@fn;y/=np.linalg.norm(y,axis=1)[:,None];q3=np.array([[m,m+1,m+2]])
                    if np.cross(x[1]-x[0],x[2]-x[0])@y.mean(0)<0:q3=q3[:,::-1]
                    nv.append(x);nn.append(y);dst.append(q3);m+=3
    v,n=np.vstack(nv),np.vstack(nn)
    return (v,n,np.vstack(out)),(v,n,np.vstack(ins))
