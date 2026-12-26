import numpy as np,json,sys
for n in sys.argv[1:]:
    z=np.load(f'/tmp/cb/{n}.npz');P=z['P'];M=z['M'];C=z['C'];a=np.linalg.norm(np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]),axis=1);A=a.sum();r=[]
    for i,x in enumerate(z['names']):
        k=M==i;s=a[k].sum()/A*100
        if s>.8:r.append((s,x[-26:],(C[k,:,:].mean((0,1))).round(2).tolist()))
    print('==',n,' ; '.join(f'{x}:{s:.0f}:{c}' for s,x,c in sorted(r,reverse=True)[:14]))
