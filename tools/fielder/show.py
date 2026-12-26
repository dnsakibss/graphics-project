import sys,pickle,math;sys.path.insert(0,'/tmp/fd');import scene
scene.COL.update(darklens=((.10,.105,.11),.7,.15),bulb=((.95,.96,.98),.2,.05))
S=scene.build(pickle.load(open(__import__('os').environ.get('PK','/tmp/fd/f0.pkl'),'rb')))
w=sys.argv[1:] or ['a','b','c']
if 'a' in w:scene.shoot(S,'/tmp/fd/a.png',scene.F)
if 'b' in w:scene.shoot(S,'/tmp/fd/b.png',scene.B)
if 'c' in w:scene.shoot(S,'/tmp/fd/c.png',az=1.5708)
if 'd' in w:scene.shoot(S,'/tmp/fd/d.png',az=0.0,res=(700,500),ang=.2)
if 'e' in w:scene.shoot(S,'/tmp/fd/e.png',az=math.pi,res=(700,500),ang=.2)
