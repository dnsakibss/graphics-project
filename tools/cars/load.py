"""Reads a GLB and stores it as a plain triangle soup: positions, normals, colours, material names. (run in Blender's Python)"""
import bpy,sys,numpy as np,json
for n in sys.argv[1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True);bpy.ops.import_scene.gltf(filepath=f'/tmp/glb/{n}.glb');bpy.context.view_layer.update()
    P,N,C,M,O=[],[],[],[],[];names=[];objs=[];info={}
    img={}
    def pix(im):
        if im.name not in img:
            a=np.empty(im.size[0]*im.size[1]*4,np.float32);im.pixels.foreach_get(a);img[im.name]=a.reshape(im.size[1],im.size[0],4)
        return img[im.name]
    for o in bpy.context.scene.objects:
        if o.type!='MESH':continue
        me=o.data;me.calc_loop_triangles();T=len(me.loop_triangles)
        if not T:continue
        W=np.array(o.matrix_world);v=np.empty(len(me.vertices)*3);me.vertices.foreach_get('co',v);v=v.reshape(-1,3)@W[:3,:3].T+W[:3,3]
        lt=np.empty(T*3,int);me.loop_triangles.foreach_get('loops',lt);vi=np.empty(T*3,int);me.loop_triangles.foreach_get('vertices',vi);mi=np.empty(T,int);me.loop_triangles.foreach_get('material_index',mi)
        cn=np.empty(len(me.loops)*3);me.corner_normals.foreach_get('vector',cn);cn=cn.reshape(-1,3)[lt]@np.linalg.inv(W[:3,:3]);cn/=np.linalg.norm(cn,axis=1)[:,None]+1e-12
        uv=None
        if me.uv_layers:uv=np.empty(len(me.loops)*2);me.uv_layers[0].uv.foreach_get('vector',uv);uv=uv.reshape(-1,2)[lt]
        col=np.ones((T*3,4))*.8;m=np.zeros(T,int)
        for k in range(max(1,len(me.materials))):
            mt=me.materials[k] if len(me.materials) else None;s=np.where(mi==k)[0] if len(me.materials) else np.arange(T)
            nm=mt.name if mt else '-'
            if nm not in names:names.append(nm)
            m[s]=names.index(nm);c=np.repeat(s*3,3)+np.tile([0,1,2],len(s))
            b=next((x for x in mt.node_tree.nodes if x.type=='BSDF_PRINCIPLED'),None) if mt and mt.use_nodes else None
            if not b:continue
            q=b.inputs['Base Color'];base=np.array(q.default_value);base[3]=b.inputs['Alpha'].default_value if not b.inputs['Alpha'].is_linked else 1
            info[nm]=dict(c=base.tolist(),met=b.inputs['Metallic'].default_value,ro=b.inputs['Roughness'].default_value,tex=q.is_linked)
            col[c]=base
            if q.is_linked and uv is not None:
                t=next((x for x in mt.node_tree.nodes if x.type=='TEX_IMAGE' and x.image),None)
                fac=next((x for x in mt.node_tree.nodes if x.type=='MIX'),None)
                if t:
                    a=pix(t.image);u=uv[c].reshape(-1,3,2);ctr=u.mean(1,keepdims=True);u=ctr+(u-ctr)*.8;u=u.reshape(-1,2)
                    px=a[(np.floor(u[:,1]%1*a.shape[0])).astype(int)%a.shape[0],(np.floor(u[:,0]%1*a.shape[1])).astype(int)%a.shape[1]]
                    f=np.array(fac.inputs[7].default_value)[:3] if fac and fac.data_type=='RGBA' and not fac.inputs[7].is_linked else 1
                    px=px.copy();px[:,:3]=np.where(px[:,:3]<=.04045,px[:,:3]/12.92,((px[:,:3]+.055)/1.055)**2.4)*f;col[c]=px
                    if not b.inputs['Alpha'].is_linked:col[c,3]=base[3]
        P.append(v[vi]);N.append(cn);C.append(col);M.append(m);O+= [np.full(T,len(objs))];objs.append(o.name)
    P=np.vstack(P).reshape(-1,3,3)[...,[0,2,1]]*[1,1,-1];N=np.vstack(N).reshape(-1,3,3)[...,[0,2,1]]*[1,1,-1]
    np.savez(f'/tmp/cb/{n}.npz',P=P.astype('f4'),N=N.astype('f4'),C=np.vstack(C).reshape(-1,3,4).astype('f4'),M=np.concatenate(M),O=np.concatenate(O),names=np.array(names),objs=np.array(objs),info=json.dumps(info));print(n,len(P))
