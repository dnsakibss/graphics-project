import sys,math,numpy as np;sys.path.insert(0,'/tmp/fd')
import body as bd;from cut import *;import scene,shapely
from shapely.geometry import Point,box
E0=np.zeros((0,3));EI=np.zeros((0,3),int)
def weld(m):
    v,n,f=m;k,i,inv=np.unique(np.round(np.c_[v,n*.02]*2e4).astype(int),axis=0,return_index=True,return_inverse=True);f=inv.reshape(-1)[f];f=f[(f[:,0]!=f[:,1])&(f[:,1]!=f[:,2])&(f[:,0]!=f[:,2])];return v[i],n[i],f
def move(m,d,wall=False):
    v,n,f=weld(m);w=v-n*d
    if not wall:return w,n,f
    e=np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]]);key={tuple(x) for x in e};b=[x for x in key if (x[1],x[0]) not in key]
    V=[w];N=[n];FF=[f];m0=len(w);Q=[]
    for a,c in b:
        q=np.array([v[a]+n[a]*.0005,v[c]+n[c]*.0005,w[c],w[a]]);nn=np.cross(q[1]-q[0],q[2]-q[0]);l=np.linalg.norm(nn)
        if l<1e-12:continue
        V.append(q);N.append(np.repeat([nn/l],4,0));Q+=[[m0,m0+1,m0+2],[m0,m0+2,m0+3]];m0+=4
    return np.vstack(V),np.vstack(N),np.vstack([f,np.array(Q)]) if Q else f
def merge(*ms):
    V,N,Q,o=[],[],[],0
    for v,n,f in ms:V.append(v);N.append(n);Q.append(f+o);o+=len(v)
    return np.vstack(V),np.vstack(N),np.vstack(Q)
def mirror(m):v,n,f=m;return v*[-1,1,1],n*[-1,1,1],f[:,::-1]
def flat(V,Q):  # polygons with their own normals
    v,n,f=[],[],[];o=0
    for q in Q:
        q=np.array(V)[list(q)] if not hasattr(q[0],'__len__') else np.array(q);nn=np.cross(q[1]-q[0],q[2]-q[0]);nn=nn/(np.linalg.norm(nn)+1e-12);v.append(q);n.append(np.repeat([nn],len(q),0));f+=[[o,o+i,o+i+1] for i in range(1,len(q)-1)];o+=len(q)
    return np.vstack(v),np.vstack(n),np.array(f)
def grid(fn,nu,nv,flip=False):  # smooth patch
    u,w=np.meshgrid(np.linspace(0,1,nu+1),np.linspace(0,1,nv+1),indexing='ij');u=u.ravel();w=w.ravel();e=1e-4;v=fn(u,w)
    a=fn(np.minimum(u+e,1),w)-fn(np.maximum(u-e,0),w);b=fn(u,np.minimum(w+e,1))-fn(u,np.maximum(w-e,0));n=np.cross(a,b);n/=np.linalg.norm(n,axis=1)[:,None]+1e-15
    i=np.arange(nu)[:,None]*(nv+1)+np.arange(nv);i=i.ravel();f=np.vstack([np.c_[i,i+nv+1,i+nv+2],np.c_[i,i+nv+2,i+1]])
    return (v,-n,f[:,::-1]) if flip else (v,n,f)
def blob(c,r,p=2.6,nu=20,nv=12,warp=None):  # rounded box
    c=np.array(c);r=np.array(r)
    def fn(u,w):
        a=2*np.pi*u;b=np.pi*(w-.5)*.999;S=lambda t:np.sign(t)*np.abs(t)**(2/p);q=np.c_[S(np.cos(b))*S(np.cos(a)),S(np.sin(b)),S(np.cos(b))*S(np.sin(a))]*r
        return (warp(q) if warp else q)+c
    m=grid(fn,nu,nv);v,n,f=m
    return m if ((v-c)*n).sum()>0 else grid(fn,nu,nv,True)
def lathe(prof,cx,cy,cz,ns=36,side=1):  # prof: (radius, x)
    p=np.array(prof,float);t=np.linspace(0,1,len(p))
    def fn(u,w):r=np.interp(w,t,p[:,0]);x=np.interp(w,t,p[:,1]);a=2*np.pi*u;return np.c_[cx+x*side,cy+r*np.cos(a),cz+r*np.sin(a)]
    return grid(fn,ns,len(p)-1)
def outward(m,c):v,n,f=m;s=((v-np.array(c))*n).sum(1).mean();return m if s>0 else (v,-n,f[:,::-1])
L=lambda p,w:LineString(p).buffer(w,cap_style='flat',join_style='round')
def path(p,n=40):return smooth(p,n,closed=False)
def wheel(cz,D='darkrim'):
    P=[];cx,cy=.80,.305;R=.312;r0=.202
    ty=[(r0-.004,-.17),(r0+.01,-.185),(R-.035,-.188),(R-.008,-.172),(R,-.15),(R,.0),(R-.004,.012),(R-.016,.024),(R-.04,.032),(r0+.03,.030),(r0+.006,.018),(r0-.002,.008)]
    P.append(('tyre',outward(lathe(ty,cx,cy,cz,40),(cx-.08,cy,cz))))
    P.append(('rim',lathe([(r0+.004,.012),(r0-.006,.014),(r0-.014,.006),(r0-.018,-.02)],cx,cy,cz,40)))
    P.append((D,lathe([(r0-.017,-.02),(r0-.03,-.13),(.05,-.13),(.0,-.13)],cx,cy,cz,40)))
    
    # five split spokes, machined faces over dark flanks, like the wheels in the photo
    for k in range(5):
        for s in(-1,1):
            a0=2*np.pi*k/5+.2
            def sp(u,w,s=s,a0=a0,top=True,wd=1.):
                r=.035+(r0-.045)*u+.004;a=a0+s*(.13+.10*u);h=.027*(1-.22*u)*wd;t=(w-.5)*2*h
                x=-.004-.028*np.sin(np.pi*np.clip(u,0,1))*.6+.004*(1-(w*2-1)**2);return np.c_[cx+x-(0 if top else .012),cy+r*np.cos(a)-t*np.sin(a),cz+r*np.sin(a)+t*np.cos(a)]
            m=grid(sp,8,2);P.append(('rim',m if m[1][:,0].mean()>0 else grid(sp,8,2,True)))
            for e in(0,1):
                def fl(u,w,e=e):
                    q=sp(u,np.full_like(u,e*1.));q[:,0]-=w*.05;return q
                m=grid(fl,8,1);P.append((D,m));v,n,f=m;P.append((D,(v,-n,f[:,::-1])))
    P.append(('rim',lathe([(.052,-.016),(.050,.0),(.034,.004),(.030,.002)],cx,cy,cz,24)));P.append(('chrome',lathe([(.030,.002),(.026,.008),(.001,.010)],cx,cy,cz,24)))
    Q=[]
    for nme,m in P:
        v,n,f=m
        if nme in('rim','chrome') and n[:,0].mean()<0:m=(v,-n,f[:,::-1])
        Q.append((nme,m))
    return Q
def make(step=.0225,tris=15000,lod=0):
    v,n,f=bd.half(step,tris)
    M=(v,n,f);parts=[]
    fr=lambda c,n:True
    def take(name,V,poly,depth=.0,wall=False,face=None,sub=()):
        nonlocal M
        M,I=cut(M,V,poly,face)
        for nm,p,d in sub:
            I,J=cut(I,V,p,None);parts.append((nm,move(J,d,d>depth+.002)))
        parts.append((name,move(I,depth,wall)));return I
    up=lambda c,n:(c[:,1]>.84)
    for cz in(1.30,-1.30):  # wheel arches, cut exactly
        o=Point(cz,.305).buffer(bd.WR,quad_segs=8 if lod else 18);M,_=cut(M,'all',o)
        a=np.linspace(-.35,np.pi+.35,12 if lod else 34);X=[]
        for t in a:
            y,z=.305+bd.WR*np.sin(t),cz+bd.WR*np.cos(t);lo,hi=.4,1.0
            for _ in range(30):
                c=(lo+hi)/2;lo,hi=(c,hi) if bd.body(np.array([c]),np.array([max(y,.2)]),np.array([z]))[0]<0 else (lo,c)
            X.append((lo,y,z))
        X=np.array(X);k=X[:,1]>.17;X=X[k]
        def lip(u,w):
            i=u*(len(X)-1);p=np.stack([np.interp(i,np.arange(len(X)),X[:,q]) for q in range(3)],1);p[:,0]-=w*.035;return p
        m=grid(lip,len(X)-1,1);v,n,f=m;s=((v-[0,.305,cz])*n)[:,1:].sum();parts.append(('paint',m if s<0 else (v,-n,f[:,::-1])))
    # --- glass, traced from the photographs
    ws=corner(f4([(778,192),(960,186),(1160,183),(1250,225),(1350,288),(1440,352),(1482,384),(1380,395),(1200,402),(1060,400),(970,390),(935,368),(880,298),(825,236)]))
    take('black',F,ws.buffer(1.),.002,False,lambda c,n:(c[:,2]>.2)&(c[:,1]>.9),[('glass',ws.buffer(-1.2),.003)])
    dlo=corner(f4([(136,290),(148,303),(240,318),(330,329),(500,360),(690,396),(820,430),(872,430),(878,418),(848,366),(808,293),(765,232),(722,197),(672,179),(560,168),(400,163),(270,163),(220,168),(198,188),(163,228),(142,265)]),.8)
    sidef=lambda c,n:(n[:,0]>.4)&(c[:,1]>.8)
    g1=soft(f4([(222,176),(316,171),(279,235),(241,310),(165,300),(146,288),(152,264),(174,226),(206,190)]))
    g2=soft(f4([(354,171),(541,175),(522,265),(498,352),(330,322),(262,312),(302,240)]))
    g3=soft(f4([(562,180),(660,187),(712,208),(755,252),(790,312),(816,372),(824,421),(690,389),(540,356),(549,270)]))
    div=L(f4([(352,170),(326,265),(316,330)]),1.2)
    belt=L(f4([(140,297),(240,316),(330,328),(500,359),(690,395),(820,429)]),.55);take('chrome',F,belt,-.002,False,lambda c,n:(n[:,0]>.4)&(c[:,1]>.8))
    take('black',F,dlo,.003,False,sidef,[('black',div,.003),('glass',g1,.0035),('glass',g2,.0035),('glass',g3,.0035)])
    rg=soft(r4([(282,178),(420,180),(600,191),(750,201),(864,209),(868,330),(862,430),(850,478),(828,500),(740,512),(600,525),(480,528),(340,515),(230,480),(160,440),(138,425),(180,330),(235,240)]))
    take('glass',B,rg,.002,False,lambda c,n:(n[:,2]<-.25)&(c[:,1]>.85))
    # --- lamps
    h=lambda *p:[(x/10+295,y/10+155) for x,y in p];t=lambda *p:[(x/7+250,y/7+220) for x,y in p]
    hl=soft(h((62,98),(90,92),(250,118),(400,128),(560,150),(640,180),(700,225),(750,310),(797,432),(700,428),(470,410),(400,372),(270,322),(190,277),(100,212),(70,140)),.2)
    take('darklens',F,hl,.004,True,None,[
        ('chrome',L(h((172,150),(200,215),(208,285)),.75),.010),('clear',soft(h((215,148),(272,150),(318,325),(228,290)),.12),.014),('chrome',L(h((290,140),(335,235),(368,350)),1.5),.010),
        ('bulb',Point(*h((405,285))[0]).buffer(1.5),.020),('chrome',soft(h((345,150),(480,152),(615,190),(560,205),(430,188),(385,185)),.15),.012),
        ('chrome',soft(h((440,255),(500,215),(600,212),(625,262),(612,300),(430,275)),.12),.018),('rim',soft(h((430,282),(610,308),(655,360),(618,405),(520,360),(425,318)),.10),.022),
        ('chrome',L(h((640,195),(705,290),(748,412)),.55),.008)])
    tl=soft(t((92,372),(120,310),(165,275),(340,215),(490,190),(518,203),(520,262),(500,310),(455,380),(435,470),(420,560),(395,650),(360,700),(300,730),(100,757),(78,752),(85,560)),.2)
    clear=soft(t((115,485),(180,500),(240,512),(290,490),(400,455),(390,560),(345,675),(250,722),(105,732)),.12)
    take('red',B,tl,-.006,True,lambda c,n:c[:,1]<1.05,[('redhi',soft(t((262,300),(485,212),(500,260),(440,345),(270,365))),-.007),
        ('darklens',Polygon(t((120,512),(298,510),(292,575),(118,580))),-.003),('darklens',Polygon(t((113,597),(290,588),(287,640),(112,649))),-.003),('redhi',Polygon(t((116,667),(330,647),(300,697),(240,712),(114,722))),-.004),('clear',clear,-.005)])
    # --- nose
    gr=soft(f4([(1444,578),(1550,571),(1700,562),(1752,560),(1758,600),(1755,640),(1690,652),(1600,658),(1500,660),(1474,630)]))
    nose=lambda c,n:(n[:,2]>.2)
    take('black',F,gr,.022,True,nose)
    li=soft(f4([(1497,768),(1580,757),(1720,748),(1748,745),(1747,778),(1700,795),(1600,807),(1497,813)]))
    take('black',F,li,.03,True,nose)
    fg=soft(f4([(1235,753),(1310,753),(1322,800),(1310,806),(1242,804),(1229,776)]))
    take('black',F,fg,.025,True)
    # --- shut lines
    sd=lambda c,n:n[:,0]>.3
    G=lambda V,p,w,face=None:take('gap',V,L(path(V is F and f4(p) or r4(p)),w),.004,False,face)
    G(F,[(958,398),(975,425),(1010,448),(1100,475),(1170,500),(1208,526)],.32,lambda c,n:c[:,1]>.7)
    G(F,[(1376,569),(1410,574),(1442,576),(1550,569),(1700,560),(1762,553)],.32,lambda c,n:c[:,1]>.6)
    G(F,[(862,432),(842,470),(829,540),(817,650),(808,762)],.3,sd)
    G(F,[(500,362),(487,425),(479,560),(476,706)],.28,sd)
    G(F,[(242,318),(216,370),(207,430),(222,498),(250,560),(276,625),(298,682)],.28,sd)
    G(F,[(298,682),(480,712),(660,745),(806,764)],.28,sd)
    G(F,[(1172,584),(1150,606),(1104,612)],.28,sd)
    G(B,[(864,470),(845,505),(832,560),(822,604)],.4)
    G(B,[(788,871),(782,905),(766,940),(720,964),(640,964),(480,945),(340,908),(220,870),(130,820),(95,770)],.5,lambda c,n:c[:,1]<.75)
    G(B,[(945,838),(1100,775),(1238,731)],.35,sd)
    G(B,[(912,162),(1000,140),(1120,112),(1300,75)],.3,lambda c,n:c[:,1]>1.2) if 0 else None
    parts.append(('paint',M))
    out=[(k,m) for k,m in parts if len(m[2])]
    # --- bits on the right side
    def on(x0,y,z):  # surface point by bisection along x
        a,b=.3,1.0
        for _ in range(40):
            c=(a+b)/2;a,b=(c,b) if bd.body(np.array([c]),np.array([y]),np.array([z]))[0]<0 else (a,c)
        return a
    def end(x,y,s):
        a,b=1.0,2.4
        for _ in range(40):
            c=(a+b)/2;a,b=(c,b) if bd.body(np.array([x]),np.array([y]),np.array([c*s]))[0]<0 else (a,c)
        return a*s
    for z,y in((-.99,.885),(-.04,.845)):
        x=on(0,y,z);out.append(('gap',blob((x-.002,y-.004,z+.01),(.006,.030,.062),2)))
        out.append(('paint',blob((x+.020,y,z),(.010,.0125,.098),3,24,8,lambda q:q+np.c_[-.020*(np.abs(q[:,2])/.098)**4,q[:,1]*0,q[:,2]*0])))
    # mirror
    mx=lambda q:q+np.c_[q[:,0]*0,q[:,0]*.10,-.42*np.abs(q[:,0]+.10)*0-.25*(q[:,0]+.1)]
    out.append(('paint',blob((.905,1.015,.742),(.112,.070,.058),3,28,16,mx)));out.append(('glass',flat(None,[[(.905+.088*math.cos(a)*abs(math.cos(a))**-.45,1.018+.050*math.sin(a)*abs(math.sin(a)+1e-9)**-.4,.684-.25*(.088*math.cos(a)*abs(math.cos(a))**-.45)) for a in np.linspace(.01,2*np.pi+.01,20,endpoint=False)][::-1]])))
    out.append(('black',blob((.775,.962,.775),(.06,.026,.035),3)))
    # black sill, wheel wells, floor
    for cz in(1.30,-1.30):
        w=bd.WR+.004;m=lathe([(w,.0),(w,-.36)],.80,.305,cz,36);v,n,f=m;c=np.array([.6,.305,cz]);m=(v,-n,f[:,::-1]) if ((v-c)*n)[:,1:].sum()>0 else m
        k=(v[f].mean(1)[:,1]>.17);out.append(('black',(m[0],m[1],m[2][k])));out.append(('black',flat(None,[[(.46,.15,cz+.36),(.46,.70,cz+.36),(.46,.70,cz-.36),(.46,.15,cz-.36)]])))
        out+=wheel(cz)
    # mudflap as in the photo
    out.append(('black',blob((.74,.22,-1.672),(.075,.085,.006),4)))
    # centre parts, right half
    def bar(y0,y1,x1,s,lift,nm,h=None):
        zz=[]
        def fn(u,w):
            x=u*x1;y=y0+(y1-y0)*w;z=np.array([end(a,b,s) for a,b in zip(x,y)]);return np.c_[x,y,z+s*lift*(1-(2*w-1)**4+.0)]
        m=grid(fn,8,4);v,n,f=m;out.append((nm,m if n[:,2].mean()*s>0 else (v,-n,f[:,::-1])))
    bar(.655,.677,.385,1,.006,'chrome')
    for y in(.70,.72,.612,.632):bar(y-.0022,y+.0022,.372 if y>.65 else .34,1,-.010,'darkrim')
    bar(.405,.413,.40,1,-.010,'chrome');bar(.44,.448,.40,1,-.010,'chrome')
    bar(.835,.865,.335,-1,.022,'paint')
    out.append(('black',blob((0,.832,end(0,.83,-1)-.004),(.30,.008,.014),4)))
    full=[]
    for k,m in out:full+= [(k,m),(k,mirror(m))]
    # single parts
    def ring(cx,cy,cz,rx,ry,t,s,tilt=0):
        def fn(u,w):
            a=2*np.pi*u;b=2*np.pi*w;r=1+0*a;return np.c_[cx+(rx+t*np.cos(b))*np.cos(a),cy+(ry+t*np.cos(b))*np.sin(a),cz+t*np.sin(b)*.9+tilt*((ry+t*np.cos(b))*np.sin(a))]
        return outward(grid(fn,28,6),(cx,cy,cz)) 
    for y,s,k in((.668,1,1.),(.945,-1,.86)):
        z=end(0,y,s)+s*.012;t=.0055*k;tl_=.35*(1 if s<0 else -1) if s<0 else -.12
        for rx,ry,dy in((.066,.045,0),(.022,.044,0),(.045,.017,.026)):
            m=ring(0,y+dy*k,z,rx*k,ry*k,t,s,tl_);v,n,f=m;full.append(('chrome',m))
        full.append(('black' if s>0 else 'paint',blob((0,y,z-s*.012),(.06*k,.04*k,.008),2)))
    # wiper, aerial, cowl
    wz=lambda x,y:end(abs(x),y,-1)-.012
    for a,b,w in(((-.02,.985),(.02,1.07),.012),((.02,1.07),(.42,1.115),.008)):
        n0=8;q=[]
        for i in range(n0):
            p=[np.array([a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t]) for t in(i/n0,(i+1)/n0)]
            pp=[(p[0][0],p[0][1]-w,wz(p[0][0],p[0][1]-w)),(p[1][0],p[1][1]-w,wz(p[1][0],p[1][1]-w)),(p[1][0],p[1][1]+w,wz(p[1][0],p[1][1]+w)),(p[0][0],p[0][1]+w,wz(p[0][0],p[0][1]+w))];q+=[pp,pp[::-1]]
        full.append(('black',flat(None,q)))
    full.append(('black',blob((0,1.445,-1.62),(.018,.018,.035),2.4)))
    full.append(('black',blob((0,1.52,-1.72),(.004,.004,.09),2,8,6,lambda q:q+np.c_[q[:,0]*0,-q[:,2]*.55,q[:,2]*0])))
    full.append(('black',flat(None,[[(-.6,.2,-1.7),(.6,.2,-1.7),(.6,.2,1.7),(-.6,.2,1.7)]])))
    # plates
    zf=end(0,.44,1)+.012;zb=end(0,.70,-1)-.010
    P=lambda y,z,s,h,w:flat(None,[[(-w,y-h,z),(w,y-h,z),(w,y+h,z),(-w,y+h,z)][::s]])
    full.append(('white',P(.445,zf,1,.083,.175)));full.append(('white',P(.725,zb-.006,-1,.083,.175)));full.append(('black',blob((0,.725,zb+.006),(.180,.088,.010),8)));full.append(('black',blob((0,.445,zf-.012),(.180,.088,.010),8)))
    return full
if __name__=='__main__':
    import pickle
    for lod,(st,t) in enumerate(((.016,19000),(.03,3200))):
        P=make(st,t,lod);T={}
        for k,m in P:T[k]=T.get(k,0)+len(m[2])
        print(T,sum(T.values()));pickle.dump(P,open('/tmp/fd/f%d.pkl'%lod,'wb'))
