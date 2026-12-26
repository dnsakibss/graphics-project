# Draws icon/portcalder.ico. Run it from the project folder; needs Pillow.
from PIL import Image, ImageDraw, ImageFilter
import math
S=2048
def base(small):
    im=Image.new('RGB',(1,S))
    top,mid,bot=(24,30,74),(214,84,92),(255,184,84)
    for y in range(S):
        t=y/(S*.66); 
        if t<.6: a,b,k=top,mid,t/.6
        else: a,b,k=mid,bot,min(1,(t-.6)/.4)
        im.putpixel((0,y),tuple(int(a[i]+(b[i]-a[i])*k) for i in range(3)))
    im=im.resize((S,S)); d=ImageDraw.Draw(im)
    hz=int(S*.66)
    r=int(S*.23); cx=int(S*.5)
    d.ellipse((cx-r,hz-int(r*1.25),cx+r,hz+int(r*.75)),fill=(255,226,150))
    dark=(20,24,46)
    if not small:
        for x0,x1,h in [(0,.09,.30),(.10,.18,.40),(.19,.25,.26),(.77,.84,.28),(.85,.93,.42),(.94,1,.31)]:
            d.rectangle((x0*S,hz-h*S,x1*S,hz),fill=(58,38,82))
            n=int(h*12)
            for i in range(n):
                for j in range(2):
                    if (i*7+j*3+int(x0*50))%3: 
                        wx=(x0+(x1-x0)*(.22+.36*j))*S; wy=hz-h*S+S*.03+i*S*.075
                        d.rectangle((wx,wy,wx+S*.014,wy+S*.03),fill=(255,196,96))
    # road
    d.rectangle((0,hz,S,S),fill=(26,30,54))
    d.polygon([(S*.43,hz),(S*.57,hz),(S*1.05,S),(-S*.05,S)],fill=(44,48,74))
    # car, front view
    c=(24,196,188); w=.36 if not small else .43
    def P(x,y): return ((.5+x*w)*S,(.90-y*w)*S)
    d.polygon([P(-.52,.50),P(-.36,.98),P(.36,.98),P(.52,.50)],fill=c)
    d.polygon([P(-.43,.54),P(-.31,.89),P(.31,.89),P(.43,.54)],fill=(16,28,52))
    d.rounded_rectangle((*P(-.86,.12),*P(-.60,-.20)),S*.02,fill=(10,12,24)); d.rounded_rectangle((*P(.60,.12),*P(.86,-.20)),S*.02,fill=(10,12,24))
    d.rounded_rectangle((*P(-.88,.56),*P(.88,.0)),S*.05,fill=c)
    d.rounded_rectangle((*P(-.36,.36),*P(.36,.12)),S*.015,fill=(14,60,74))
    for s in (-1,1):
        x=.63*s; d.rounded_rectangle((*P(x-.17,.42),*P(x+.17,.18)),S*.03,fill=(255,246,206))
    gl=Image.new('RGB',(S//4,S//4)); g=ImageDraw.Draw(gl)
    for s in (-1,1):
        x,y=P(.63*s,.30); q=S*.09; g.ellipse(((x-q)/4,(y-q)/4,(x+q)/4,(y+q)/4),fill=(150,120,60))
    gl=gl.filter(ImageFilter.GaussianBlur(S/4*.03)).resize((S,S))
    from PIL import ImageChops
    im=ImageChops.add(im,gl)
    m=Image.new('L',(S,S)); ImageDraw.Draw(m).rounded_rectangle((S*.02,S*.02,S*.98,S*.98),S*.2,fill=255)
    im.putalpha(m); return im
A,B=base(False),base(True)
sizes=[256,128,64,48,32,24,20,16]
ims=[(A if s>=48 else B).resize((s,s),Image.LANCZOS) for s in sizes]
ims[0].save('icon/portcalder.ico',append_images=ims[1:],sizes=[(s,s) for s in sizes])
