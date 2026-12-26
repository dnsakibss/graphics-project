import numpy as np, json
from scipy.optimize import least_squares
# name: prior(x,y,z), sigma, front px, rear px
P={
'rwheel':((.79,.305,-1.30),(.015,.003,.003),(65,194),None),
'fwheel':((.79,.305,1.30),(.015,.003,.003),(261,230),(531,239)),
'gapB_top':((.80,.93,-.03),(.03,.05,.08),(145,126),(456,186)),
'gapB_bot':((.80,.27,-.05),(.03,.05,.08),(139.5,211),(467.5,289)),
'dgl_bot':((.75,1.02,-1.75),(.04,.05,.1),(55,109),(329,217)),
'dgl_top':((.63,1.33,-1.62),(.05,.05,.1),(74,77.5),(315,161)),
'gapC_belt':((.77,.98,-1.0),(.03,.05,.1),(80,114.5),(382,207)),
'handleR':((.83,.88,-.90),(.03,.05,.1),(84.5,132),(411,226)),
'handleF':((.83,.85,.10),(.03,.05,.1),(151,144),(473,205)),
'gapA_belt':((.80,.88,.95),(.03,.05,.1),(229.5,145),None),
'gapA_bot':((.80,.27,.92),(.03,.05,.1),(222,225),None),
'mirror':((.90,1.0,.72),(.05,.05,.1),(209,127.5),(516,165)),
'winB_top':((.62,1.36,-.10),(.05,.05,.1),(159,78),(425,129)),
'apil':((.74,.93,.92),(.05,.05,.1),(236,141),(501,175.5)),
'tl_tip':((.78,.98,-1.88),(.04,.05,.1),(37.5,119),(322.5,248)),
'tl_ti':((.64,.96,-2.13),(.04,.05,.1),None,(266,266)),
'tl_bi':((.66,.64,-2.17),(.04,.05,.1),None,(262.5,327)),
'tl_bo':((.80,.65,-2.0),(.04,.05,.1),None,(301,322.5)),
'archR':((.84,.665,-1.30),(.01,.03,.03),(60,156),(402.5,277)),
'archF':((.84,.665,1.30),(.01,.03,.03),(259,174.5),None),
'archR_b':((.82,.33,-1.66),(.02,.05,.06),(45,201),(359,360)),
'archR_f':((.82,.25,-.95),(.02,.05,.06),(92.5,207.5),(421,322)),
'tg_br':((.62,.56,-2.17),(.04,.05,.06),None,(257.5,345)),
'tg_bl':((-.62,.56,-2.17),(.04,.05,.06),None,(91,307)),
'gl_br':((.62,1.03,-2.03),(.05,.05,.08),None,(277.5,230)),
'gl_bl':((-.62,1.03,-2.03),(.05,.05,.08),None,(100,216)),
'gl_tr':((.55,1.38,-1.83),(.05,.05,.08),None,(281,161)),
'sp_l':((-.56,1.42,-1.88),(.05,.04,.08),None,(135,151)),
'gl_bc':((0,.96,-2.13),(.002,.05,.06),None,(185,240)),
'rbadge':((0,.91,-2.16),(.002,.05,.06),None,(154.5+0,249.5)),
'rbump':((0,.30,-2.22),(.002,.06,.03),None,(185,392)),
'hl_in':((.50,.62,2.10),(.05,.05,.06),(381,200),None),
'hl_tip':((.76,.80,1.62),(.04,.05,.1),(301,165),None),
'hl_top':((.62,.76,1.93),(.05,.05,.1),(357.5,171),None),
'gr_tl':((.42,.76,2.08),(.05,.05,.06),(380,179),None),
'gr_tr':((-.42,.76,2.08),(.05,.05,.06),(457.5,175),None),
'gr_bl':((.36,.64,2.13),(.05,.05,.06),(394.5,200),None),
'gr_br':((-.36,.64,2.13),(.05,.05,.06),(459,195),None),
'fbadge':((0,.70,2.15),(.002,.05,.04),(429,187.5),None),
'fbump':((0,.20,2.13),(.002,.05,.05),(410,250.5),None),
'ws_r':((.68,.95,.98),(.05,.05,.1),(260,134),None),
'ws_l':((-.68,.95,.98),(.05,.05,.1),(391,131),None),
'ws_tr':((.52,1.40,.22),(.05,.05,.1),(211,81),None),
'ws_tl':((-.52,1.40,.22),(.05,.05,.1),(310,80),None),
'fog':((.62,.36,2.05),(.04,.05,.06),(337.5,230),None),
'roofR':((.55,1.45,-1.90),(.05,.04,.1),(67.5,69),None),
}
# plate corners rear: 0.33 x .165 japanese-size white sheet
for n,(x,y) in {'pl1':(-.165,.165),'pl2':(.165,.165),'pl3':(-.165,0),'pl4':(.165,0)}.items():
    px={'pl1':(137,274.5),'pl2':(181,282.5),'pl3':(134,303),'pl4':(179,313)}[n]
    P[n]=((x,.66+y,-2.17),(.02,.05,.05),None,px)
sym=[('tg_br','tg_bl'),('gl_br','gl_bl'),('gr_tl','gr_tr'),('gr_bl','gr_br'),('ws_r','ws_l'),('ws_tr','ws_tl')]
N=list(P);X0=np.array([P[n][0] for n in N]);S=np.array([P[n][1] for n in N])
def look(eye,tgt):
    f=tgt-eye;f/=np.linalg.norm(f);r=np.cross(f,[0,1,0]);r/=np.linalg.norm(r);u=np.cross(r,f);return np.array([r,u,-f])
def proj(c,X,wh):
    # yaw,pitch,dist,roll,logf,tx,ty
    yaw,pit,d,roll,lf,tx,ty=c;e=np.array([np.sin(yaw)*np.cos(pit),np.sin(pit),np.cos(yaw)*np.cos(pit)])*d
    R=look(e,np.zeros(3));q=(X-np.array([0,.7,0])-e)@R.T
    # handedness: world x=right side of the car, z fwd, y up => left handed; mirror
    f=np.exp(lf);u=f*q[:,0]/-q[:,2];v=f*q[:,1]/-q[:,2];cr,sr=np.cos(roll),np.sin(roll)
    return np.stack([wh[0]/2-(u*cr-v*sr)+tx,wh[1]/2-(u*sr+v*cr)+ty],1)
fi=[i for i,n in enumerate(N) if P[n][2]];ri=[i for i,n in enumerate(N) if P[n][3]]
fp=np.array([P[N[i]][2] for i in fi]);rp=np.array([P[N[i]][3] for i in ri])
def un(p):return p[:7],p[7:14],p[14:].reshape(-1,3)
def res(p):
    a,b,X=un(p);r=[((proj(a,X[fi],(500,320))-fp)/1.0).ravel(),((proj(b,X[ri],(638,480))-rp)*W[:,None]).ravel(),((X-X0)/S).ravel()]
    for q,w in sym:
        d=X[N.index(q)]-X[N.index(w)]*[-1,1,1];r.append(d/.01)
    return np.concatenate(r)
W=np.ones(len(ri))
best=None
for yf in(.7,.9,1.1):
  for yr,lf0 in((2.2,6.4),(2.6,6.8),(2.5,6.1)):
    p0=np.concatenate([[yf,.1,9,0,np.log(900),0,0],[yr,.3,6,0,lf0,0,0],X0.ravel()])
    s=least_squares(res,p0,loss='soft_l1',max_nfev=150)
    if best is None or s.cost<best.cost:best=s
a,b,X=un(best.x);print('cost',best.cost,'camF',a.round(3),'camR',b.round(3))
pf=proj(a,X[fi],(500,320));pr=proj(b,X[ri],(638,480));E={}
for i,q,t in zip(fi,pf,fp):E.setdefault(i,[]).append(np.linalg.norm(q-t))
for i,q,t in zip(ri,pr,rp):E.setdefault(i,[]).append(np.linalg.norm(q-t))
for i,n in enumerate(N):print(f'{n:10s}',X[i].round(3),'was',X0[i],'err',np.round(E[i],1))
json.dump(dict(f=list(a),r=list(b),pts={n:list(X[i]) for i,n in enumerate(N)}),open('/tmp/fd/cam.json','w'))
