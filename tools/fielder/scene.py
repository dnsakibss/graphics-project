import bpy,sys,math,numpy as np
from mathutils import Matrix,Vector
sys.path.insert(0,'/tmp/fd');from cut import F,B
COL=dict(paint=((.62,.64,.66),.75,.28),glass=((.012,.015,.017),0,.04),black=((.012,.012,.013),0,.35),gap=((.004,.004,.004),0,.8),chrome=((.8,.8,.82),1,.12),lens=((.55,.57,.6),.6,.12),red=((.28,.004,.008),0,.06),tyre=((.014,.014,.015),0,.8),rim=((.55,.56,.58),.9,.22),darkrim=((.02,.02,.022),.5,.3),clear=((.62,.62,.60),.5,.18),redhi=((.75,.02,.02),0,.08),white=((.9,.9,.88),0,.5),amber=((.8,.25,.02),0,.2))
def build(parts):
    bpy.ops.wm.read_factory_settings(use_empty=True);S=bpy.context.scene
    for k,(name,(v,n,f)) in enumerate(parts):
        if not len(f):continue
        me=bpy.data.meshes.new(name);u,inv=np.unique(f,return_inverse=True);vv=v[u][:,[0,2,1]];nn=n[u][:,[0,2,1]];ff=inv.reshape(-1,3)[:,::-1]
        me.from_pydata(vv.tolist(),[],ff.tolist());me.update();me.polygons.foreach_set('use_smooth',[True]*len(me.polygons));me.normals_split_custom_set_from_vertices(nn.tolist())
        o=bpy.data.objects.new(name,me);S.collection.objects.link(o)
        m=bpy.data.materials.get(name)
        if not m:
            m=bpy.data.materials.new(name);m.use_nodes=True;b=m.node_tree.nodes['Principled BSDF'];c,me_,ro=COL[name];b.inputs['Base Color'].default_value=(*c,1);b.inputs['Metallic'].default_value=me_;b.inputs['Roughness'].default_value=ro
            if name=='paint':b.inputs['Coat Weight'].default_value=.6
        me.materials.append(m)
    w=bpy.data.worlds.new('w');S.world=w;w.use_nodes=True;nt=w.node_tree;bg=nt.nodes['Background'];tc=nt.nodes.new('ShaderNodeTexCoord');sp=nt.nodes.new('ShaderNodeSeparateXYZ');cr=nt.nodes.new('ShaderNodeValToRGB');nt.links.new(tc.outputs['Generated'],sp.inputs[0]);nt.links.new(sp.outputs[2],cr.inputs[0]);nt.links.new(cr.outputs[0],bg.inputs[0])
    e=cr.color_ramp.elements;e[0].position=.0;e[0].color=(.16,.15,.14,1);e[1].position=.6;e[1].color=(1,1,1,1);a=cr.color_ramp.elements.new(.03);a.color=(.45,.47,.5,1);bg.inputs[1].default_value=.9
    s=bpy.data.objects.new('s',bpy.data.lights.new('s','SUN'));s.data.energy=1.5;s.data.angle=.3;s.rotation_euler=(.5,.5,.2);S.collection.objects.link(s)
    bpy.ops.mesh.primitive_plane_add(size=40);g=bpy.context.object;m=bpy.data.materials.new('g');m.use_nodes=True;m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value=(.32,.31,.30,1);g.data.materials.append(m)
    S.render.engine='CYCLES';S.cycles.samples=16;S.cycles.use_denoising=True;S.view_settings.view_transform='Standard';return S
def shoot(S,out,V=None,az=None,el=.05,dist=14,res=(1000,500),scale=2,ang=.36):
    c=bpy.data.objects.new('c',bpy.data.cameras.new('c'));S.collection.objects.link(c);S.camera=c
    if V:
        R=V['R'];cr,sr=math.cos(V['roll']),math.sin(V['roll']);r,u,b=R;M=lambda a:Vector((a[0],a[2],a[1]))
        # image is mirrored in the fit because (x right, y up, z forward) is left-handed
        X=M(-r*cr+u*sr) ;Y=M(r*sr+u*cr);Z=M(b)
        c.matrix_world=Matrix(((X[0],Y[0],Z[0],V['eye'][0]),(X[1],Y[1],Z[1],V['eye'][2]),(X[2],Y[2],Z[2],V['eye'][1]),(0,0,0,1)))
        w,h=V['wh'];S.render.resolution_x=w*scale;S.render.resolution_y=h*scale;c.data.sensor_width=36;c.data.lens=V['f']*36/w;c.data.shift_x=-V['tx']/w;c.data.shift_y=V['ty']/w
    else:
        t=Vector((0,0,.72));d=Vector((math.sin(az)*math.cos(el),math.cos(az)*math.cos(el),math.sin(el)));c.location=t+d*dist;c.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler();c.data.angle=ang;S.render.resolution_x,S.render.resolution_y=res
    S.render.filepath=out;bpy.ops.render.render(write_still=True)
