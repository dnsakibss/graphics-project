"""Builds cars/<id>.car for the game: python build.py id model   (model 'fielder' comes from tools/fielder)"""
import sys,re,json,struct,pickle,numpy as np
sys.path.insert(0,'/tmp/gt')
import norm,bpy
from scipy.spatial import cKDTree
PLAIN,GLASS,CLOTH,LAMP,CHROME,CLEAN=0,8,11,14,15,19
OUT='/home/user/portcalder/cars/'
def weld(P,N,C,q=2e4):
    k=np.round(np.c_[P.reshape(-1,3)*q,N.reshape(-1,3)*30,C.reshape(-1,3)*40]).astype(int);_,i,inv=np.unique(k,axis=0,return_index=True,return_inverse=True);inv=inv.reshape(-1,3)
    ok=(inv[:,0]!=inv[:,1])&(inv[:,1]!=inv[:,2])&(inv[:,0]!=inv[:,2]);return P.reshape(-1,3)[i],N.reshape(-1,3)[i],C.reshape(-1,3)[i],inv[ok]
def decimate(P,N,C,target):
    """fewer triangles; normals and colours come back from the original surface"""
    if len(P)<=target or len(P)<60:return weld(P,N,C)
    bpy.ops.wm.read_factory_settings(use_empty=True);k=np.round(P.reshape(-1,3)*5e3).astype(int);_,i,inv=np.unique(k,axis=0,return_index=True,return_inverse=True);f=inv.reshape(-1,3);f=f[(f[:,0]!=f[:,1])&(f[:,1]!=f[:,2])&(f[:,0]!=f[:,2])]
    me=bpy.data.meshes.new('b');me.from_pydata(P.reshape(-1,3)[i].tolist(),[],f.tolist());me.validate();o=bpy.data.objects.new('b',me);bpy.context.scene.collection.objects.link(o)
    d=o.modifiers.new('d','DECIMATE');d.ratio=min(1,target/len(f));e=o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    v=np.empty(len(e.vertices)*3);e.vertices.foreach_get('co',v);v=v.reshape(-1,3);e.calc_loop_triangles();T=np.array([t.vertices for t in e.loop_triangles])
    if not len(T):return weld(P,N,C)
    Q=v[T];g=np.cross(Q[:,1]-Q[:,0],Q[:,2]-Q[:,0]);l=np.linalg.norm(g,axis=1);Q=Q[l>1e-10];g=g[l>1e-10]/l[l>1e-10][:,None]
    pv=(P+ (P.mean(1,keepdims=True)-P)*.02).reshape(-1,3);kd=cKDTree(pv);q=(Q+(Q.mean(1,keepdims=True)-Q)*.02).reshape(-1,3);ds,ix=kd.query(q,k=12);nn=N.reshape(-1,3)[ix];s=(nn*np.repeat(g,3,0)[:,None]).sum(2)-ds/(ds[:,:1]+.004)*.12
    b=s.argmax(1);a=np.arange(len(q));n=nn[a,b];bad=(n*np.repeat(g,3,0)).sum(1)<.3;n[bad]=np.repeat(g,3,0)[bad];return weld(Q,n.reshape(-1,3,3),C.reshape(-1,3)[ix[a,b]].reshape(-1,3,3))
def classify(P,C,M,names,info,paint,cfg):
    F=len(P);mat=np.zeros(F,int);tint=np.zeros(F,bool);col=C[...,:3].copy();lum=C[...,:3].mean((1,2))
    for i,x in enumerate(names):
        k=M==i
        if not k.any():continue
        I=info.get(x,{});c=np.array(I.get('c',[.5,.5,.5,1]));met=I.get('met',0);r,g,b=C[k][...,:3].mean((0,1));al=C[k][...,3].mean();L=(r+g+b)/3
        rule=next((v for q,v in cfg.get('mat',[]) if re.search(q,x,re.I)),None)
        if rule:
            mat[k]=rule[0]
            if len(rule)>1 and rule[1] is not None:col[k]=rule[1]
            if rule[0]==CLEAN and len(rule)<3:tint[k]=True
        elif x in paint:mat[k]=CLEAN;tint[k]=True;col[k]=1
        elif re.search(r'tyre|tire|gum',x,re.I):mat[k]=CLOTH;col[k]=.02
        elif r>.12 and g<r*.3 and b<r*.3:mat[k]=GLASS;col[k]=[.75,.02,.015]
        elif re.search(r'glass|window|vidr|winsh',x,re.I) and not re.search(r'light|trim|surr',x,re.I) or al<.9 and L<.12:mat[k]=GLASS;col[k]=[.05,.055,.06]
        elif met>.6 and L>.12 or re.search('chrom|cromo',x,re.I):mat[k]=CHROME;col[k]=np.maximum(col[k],.45)
        else:mat[k]=PLAIN;col[k]=np.maximum(col[k],.012)
    return mat,tint,col
def run(cid,model,front,rear,b0=26000,b1=4500,w0=3600,w1=420,pw=.24):
    cfg=norm.CFG.get(model,{})
    if model=='fielder':
        RULE=dict(paint=(CLEAN,1),glass=(GLASS,[.05,.055,.06]),black=(PLAIN,[.016]*3),gap=(CLOTH,[.006]*3),chrome=(CHROME,[.72]*3),darklens=(PLAIN,[.035]*3),bulb=(LAMP,[.75,.75,.70]),clear=(PLAIN,[.5,.5,.47]),red=(GLASS,[.42,.008,.01]),redhi=(GLASS,[.95,.03,.03]),tyre=(CLOTH,[.016]*3),rim=(CHROME,[.52,.53,.55]),darkrim=(PLAIN,[.02]*3),white=(PLAIN,[.9,.9,.88]))
        S=[]
        for lod in(0,1):
            Z=pickle.load(open(f'/tmp/fd/f{lod}.pkl','rb'));P=[];N=[];M=[];T=[];K=[]
            for nm,(v,n,f) in Z:
                if nm=='white':continue
                m,c=RULE[nm];P.append(v[f]);N.append(n[f]);M.append(np.full(len(f),m));T.append(np.full(len(f),nm=='paint'));K.append(np.broadcast_to(np.array(c,float),(len(f),3,3)))
            f=[-1,1,1];S.append([np.vstack(P)*f,np.vstack(N)*f,np.concatenate(M),np.concatenate(T),np.vstack(K).copy()])
        src=S
    else:
        P,N,C,M,O,names,objs,info,paint=norm.load(model);print(model,len(P),end=' ')
        k=~np.array([bool(re.search(cfg.get('strip','plate$|plate[^a-z]|licen'),x,re.I)) for x in names])[M]
        ruled=np.array([any(re.search(q,x,re.I) for q,_ in cfg.get('mat',[])) for x in names])[M]
        k&=~np.array([bool(re.search('head.?lights?.?glass',x,re.I)) for x in names])[M]
        if 'dropfront' in cfg:k&=~(np.array([bool(re.search(cfg['dropfront'],x)) for x in names])[M]&(P[...,2].mean(1)>1.3))
        k&=ruled|~((C[...,3].mean(1)<.75)&(C[...,:3].mean((1,2))>.04)&~((C[...,0].mean(1)>2.5*C[...,1].mean(1))) if not cfg.get('keepclear') else np.zeros(len(P),bool))
        P,N,C,M=P[k],N[k],C[k],M[k];mat,tint,col=classify(P,C,M,names,info,paint,cfg)
        o=np.lexsort((~tint,));key=np.round(np.c_[P[o].mean(1),np.sort(P[o].reshape(len(P),-1),1)[:,:3]]*2e3).astype(int);_,i=np.unique(key,axis=0,return_index=True);o=o[i];P,N,M,mat,tint,col=P[o],N[o],M[o],mat[o],tint[o],col[o]
        src=[[P,N,mat,tint,col]]
    if cfg.get('dedupe'):  # panels that lie on the back of a painted one
        import trimesh;from trimesh.ray.ray_pyembree import RayMeshIntersector as RM
        P,N,mat,tint,col=src[0];Z=P[tint];rm=RM(trimesh.Trimesh(Z.reshape(-1,3),np.arange(len(Z)*3).reshape(-1,3),process=False));g=np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]);g/=np.linalg.norm(g,axis=1)[:,None]+1e-12
        o=P.mean(1)-g*.004;loc,ray,_=rm.intersects_location(o,g,multiple_hits=False);d=np.full(len(P),9.);d[ray]=np.linalg.norm(loc-o[ray],axis=1);k=tint|(d>.008);src[0]=[x[k] for x in src[0]];print('dropped',(~k).sum(),end=' ')
        if model!='fielder':M=M[k]
    # wheels
    P=src[0][0];Vt=P.reshape(-1,3);side=Vt[:,0]>.45;gy=np.percentile(Vt[side&(Vt[:,1]<np.percentile(Vt[side,1],1)+.03),1],2);def_=[]
    MT=np.repeat(src[0][2]*0 if model=='fielder' else M,3)
    for sg in(1,-1):
        q=side&(Vt[:,2]*sg>.5);t=q&(Vt[:,1]<gy+.012);zc=(np.percentile(Vt[t,2],3)+np.percentile(Vt[t,2],97))/2
        ms=np.bincount(MT[t]).argmax();u=Vt[q&(MT==ms)&(np.abs(Vt[:,2]-zc)<.5)];best=(0,)
        for z0 in zc+np.linspace(-.06,.06,25):
            y=u[:,1]-gy;k=(y>.08)&(y<.8);r=((u[k,2]-z0)**2+y[k]**2)/(2*y[k]);h,e=np.histogram(r,np.arange(.2,.45,.003));j=h.argmax()
            if h[j]>best[0]:best=(h[j],z0,np.median(r[(r>e[j])&(r<e[j+1])]),u[k][np.abs(r-(e[j]+e[j+1])/2)<.006])
        def_.append(best)
    R=def_[0][2];ca=np.array([0,gy+R,def_[0][1]]);cb=np.array([0,gy+R,def_[1][1]]);xi,xo=def_[0][3][:,0].min(),def_[0][3][:,0].max()
    print(f'R {R:.3f} zf {ca[2]:.3f} zr {cb[2]:.3f} x {xi:.3f}..{xo:.3f} ground {gy:.3f} axle {ca[1]:.3f}',end=' ')
    for s in src:s[0]=s[0]-[0,gy,0]
    ca[1]-=gy;cb[1]-=gy;P=src[0][0]
    hx,hy=np.percentile(np.abs(P[src[0][3]][...,0]),99.0),P[src[0][3]][...,1].max()
    lods=[]
    for li,(bb,ww) in enumerate(((b0,w0),(b1,w1))):
        P,N,mat,tint,col=[x.copy() for x in src[min(li,len(src)-1)]]
        def inw(cz,cy):q=np.hypot(P[...,1]-cy,P[...,2]-cz).max(1)<R*1.015;return q&(np.abs(P[...,0]).min(1)>xi-.03)&(np.abs(P[...,0]).max(1)<xo+.05)&~tint
        wa,wb=inw(ca[2],ca[1]),inw(cb[2],cb[1]);w=wa&(P[...,0].mean(1)>0);body=~(wa|wb)
        out=[]
        for q,bud,isw in((body,bb,0),(w,ww,1)):
            p,n,m,t,co=P[q],N[q],mat[q],tint[q],col[q]
            if isw:p=(p-[(xi+xo)/2,ca[1],ca[2]])/R
            # what can be seen, and from which side
            pos,neg,g=norm.visible(np.vstack([P[body],P[wa|wb]]) if not isw else p,140 if not isw else 90);pos,neg,g=pos[:len(p)],neg[:len(p)],g[:len(p)]
            if isw:
                back=p[...,0].mean(1)<-.15
                pos,neg=np.where(back&(g[:,0]<-.5),0,pos),neg
            vis=pos+neg>.25;fl=neg>pos;p[fl]=p[fl][:,::-1];n[fl]=n[fl][:,::-1];co[fl]=co[fl][:,::-1];g[fl]*=-1
            sgn=np.sign((n*g[:,None]).sum(2));sgn[sgn==0]=1;n=n*sgn[...,None]
            p,n,m,t,co=p[vis],n[vis],m[vis],t[vis],co[vis];tot=len(p);parts=[]
            for mm in np.unique(m):
                for tt in(True,False):
                    k=(m==mm)&(t==tt)
                    if not k.any():continue
                    parts.append((mm,tt,decimate(p[k],n[k],co[k],max(60,int(bud*k.sum()/tot)))))
            if not isw and li==0:  # a dark lining, so that no light shows through the joints
                k=t|((m==GLASS)&(co[:,0,0]<.1));k&=np.abs(p[...,0]).max(1)<hx*.93;L=decimate(p[k]-n[k]*.018,n[k],co[k]*0+.01,6000 if model=='fielder' else 3500);parts.append((CLOTH,False,L) if model=='fielder' else (CLEAN,True,L))
            out.append(parts);print(('wheel' if isw else 'body')+str(li),tot,'->',sum(len(x[2][3]) for x in parts),end=' ')
        lods.append(out)
    # number plates: flat boxes just proud of the bumper and the tail gate
    B=np.vstack([x[2][0][x[2][3]] for x in lods[0][0]]);pl=[]
    import trimesh;from trimesh.ray.ray_pyembree import RayMeshIntersector as RM
    rm=RM(trimesh.Trimesh(B.reshape(-1,3),np.arange(len(B)*3).reshape(-1,3),process=False))
    for y,s in((front,1),(rear,-1)):
        X,Yy=np.meshgrid(np.linspace(-pw,pw,9),np.linspace(y-.08,y+.08,5));o=np.c_[X.ravel(),Yy.ravel(),np.full(X.size,4.*s)];h=rm.intersects_location(o,np.repeat([[0,0,-1.*s]],len(o),0),multiple_hits=False)[0];z=np.percentile(h[:,2]*s,85)*s if len(h) else 2.2*s
        z+=s*.012;pl.append((y,z))
        for hw,hh,zz,mm,cc in((pw+.008,.090,z-s*.004,PLAIN,.02),(pw,.083,z,13,.95)):
            q=np.array([[-hw,y-hh,zz],[hw,y-hh,zz],[hw,y+hh,zz],[-hw,y+hh,zz]])[::s]
            e=np.array([[-hw,y-hh,zz],[hw,y-hh,zz],[hw,y+hh,zz],[-hw,y+hh,zz]]);r=e-[0,0,s*.03]
            V=[q];Nn=[np.repeat([[0,0,s*1.]],4,0)]
            if mm==PLAIN:
                for i in range(4):
                    j=(i+1)%4;qq=np.array([e[i],e[j],r[j],r[i]]);d=qq.mean(0)-[0,y,zz];d[2]=0;d/=np.linalg.norm(d);d=np.eye(3)[np.abs(d).argmax()]*np.sign(d[np.abs(d).argmax()]);V.append(qq);Nn.append(np.repeat([d],4,0))
            V,Nn=np.vstack(V),np.vstack(Nn);f=np.vstack([[4*i+np.array([0,1,2]),4*i+np.array([0,2,3])] for i in range(len(V)//4)]).reshape(-1,3)
            for L in lods:L[0].append((mm,False,(V,Nn,np.full((len(V),3),cc),f)))
    hl=max(np.abs(B[...,2]).max(),0);hd=struct.pack('<4s11f',b'CAR1',hl,hx,hy,ca[2],cb[2],(xi+xo)/2,R,pw,pl[0][0],pl[0][1],0)+struct.pack('<2f',pl[1][0],pl[1][1])
    with open(OUT+cid+'.car','wb') as f:
        f.write(hd)
        for L in lods:
            for part in L:
                f.write(struct.pack('<i',len(part)))
                for mm,tt,(v,n,c,t) in part:
                    a=np.zeros(len(v),dtype=[('p','<i2',3),('n','i1',3),('c','u1',3)]);a['p']=np.clip(np.round(v*8000),-32767,32767);a['n']=np.round(n/np.maximum(np.linalg.norm(n,axis=1),1e-9)[:,None]*127);a['c']=np.clip(np.round(np.sqrt(np.clip(c,0,1))*255),0,255)
                    f.write(struct.pack('<4i',mm,int(tt),len(v),len(t)*3));f.write(a.tobytes());f.write(t.astype('<u2' if len(v)<65536 else '<u4').tobytes())
        print(f'| halfL {hl:.2f} halfW {hx:.2f} h {hy:.2f} bytes {f.tell()}')
if __name__=='__main__':
    for a in sys.argv[1:]:
        c=json.load(open('/tmp/gt/set.cfg'))[a];run(a,c['model'],c['front'],c['rear'],**c.get('opt',{}))
