"""A small offline renderer: OpenGL on the CPU (Mesa llvmpipe), many jittered sub-frames per frame.
Averaging the sub-frames gives real motion blur, depth of field, soft glossy reflections and anti-aliasing in one step."""
import moderngl, numpy as np, math, os
from PIL import Image, ImageFont, ImageDraw
F32 = "f4"
def norm(v): v = np.asarray(v, float); return v / (np.linalg.norm(v) + 1e-12)
def T(x=0, y=0, z=0): m = np.eye(4); m[:3, 3] = (x, y, z); return m
def Sc(x=1, y=None, z=None): return np.diag([x, x if y is None else y, x if z is None else z, 1.0])
def R(ax, deg):
    a = math.radians(deg); c, s = math.cos(a), math.sin(a); m = np.eye(4); i, j = {"x": (1, 2), "y": (2, 0), "z": (0, 1)}[ax]; m[i, i] = m[j, j] = c; m[i, j] = -s; m[j, i] = s; return m
def look(eye, at, up=(0, 1, 0), roll=0):
    f = norm(np.subtract(at, eye)); r = norm(np.cross(f, up)); u = np.cross(r, f)
    if roll: a = math.radians(roll); r, u = r * math.cos(a) + u * math.sin(a), u * math.cos(a) - r * math.sin(a)
    m = np.eye(4); m[0, :3], m[1, :3], m[2, :3] = r, u, -f; m[:3, 3] = -m[:3, :3] @ np.asarray(eye, float); return m
def persp(fovy, asp, n=.05, f=400.0):
    t = 1 / math.tan(math.radians(fovy) / 2); m = np.zeros((4, 4)); m[0, 0] = t / asp; m[1, 1] = t; m[2, 2] = (f + n) / (n - f); m[2, 3] = 2 * f * n / (n - f); m[3, 2] = -1; return m
def lin(c):
    """'#RRGGBB' (sRGB) -> linear rgb"""
    v = np.array([int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)]); return np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)

ENV = """
const int NL=7; uniform vec4 Ld[NL]; uniform vec4 Lu[NL]; uniform vec4 Lc[NL]; uniform vec3 envAmb; uniform vec3 envAmb2;
vec3 env(vec3 d,float rough){ vec3 c=mix(envAmb2,envAmb,smoothstep(-.6,.8,d.y));
 for(int i=0;i<NL;i++){ if(Lc[i].w<=0.) continue; /* negative colours are black flags: they carve dark lines into chrome on white */ vec3 n=Ld[i].xyz,u=Lu[i].xyz,v=cross(n,u); float k=dot(d,n); if(k<=0.02) continue; vec2 p=vec2(dot(d,u),dot(d,v))/k; vec2 h=vec2(Ld[i].w,Lu[i].w);
  float s=.03+rough*1.1; vec2 a=smoothstep(-h-s,-h+s,p)*(1.-smoothstep(h-s,h+s,p)); float nrm=1./(1.+rough*1.6/(h.x+h.y+.1)); c+=Lc[i].rgb*Lc[i].w*a.x*a.y*nrm; } return max(c,vec3(0)); }
"""
VS = """#version 330
uniform mat4 VP; uniform mat4 M; in vec2 p; out vec2 uv; out vec3 wp; out vec2 lp; uniform vec2 size;
void main(){ lp=p*size*.5; vec4 w=M*vec4(lp,0,1); wp=w.xyz; uv=p*.5+.5; gl_Position=VP*w; }"""
FS_PANEL = """#version 330
in vec2 uv; in vec3 wp; in vec2 lp; out vec4 o; uniform sampler2D tex; uniform vec4 crop; uniform vec2 size; uniform float radius; uniform float alpha; uniform float bright; uniform vec3 eye; uniform vec3 nrm;
uniform float gloss; uniform float rough; uniform float edge; uniform vec3 edgeCol; uniform vec3 tint; uniform float useTex; uniform vec4 wipe; uniform float premul; uniform float shade; uniform vec4 rad4;
""" + ENV + """
float sd(vec2 q,vec2 b,vec4 r){ float rr=q.x>0.?(q.y>0.?r.x:r.y):(q.y>0.?r.z:r.w); vec2 d=abs(q)-b+rr; return min(max(d.x,d.y),0.)+length(max(d,0.))-rr; }
void main(){ vec4 rr=rad4.x<0.?vec4(radius):rad4; float d=sd(lp,size*.5,rr); float aa=max(fwidth(d),1e-6); float a=clamp(.5-d/aa,0.,1.);
 if(wipe.w>.5){ float w=dot(lp/size.y,wipe.xy)-wipe.z; float wa=max(fwidth(w),1e-6); a*=clamp(.5+w/wa,0.,1.); }
 if(a<=0.) discard; vec2 t=crop.xy+vec2(uv.x,1.-uv.y)*crop.zw; vec4 c=useTex>.5?texture(tex,t):vec4(1); if(premul>.5&&c.a>0.) c.rgb/=max(c.a,.004);
 vec3 V=normalize(eye-wp),N=nrm; if(dot(N,V)<0.) N=-N; float nv=clamp(dot(N,V),0.,1.); float fr=.04+.96*pow(1.-nv,5.);
 vec3 col=c.rgb*tint*bright*mix(1.,.35+.65*nv,shade); if(gloss>0.) col+=env(reflect(-V,N),rough)*fr*gloss;
 float e=smoothstep(-edge*1.6,-edge*.2,d)*step(1e-5,edge); if(e>0.) col+=edgeCol*e*(.35+1.4*env(reflect(-V,normalize(N+vec3(lp/size,0.)*1.2)),.45));
 a*=c.a*alpha; col=clamp(col,0.,60.); if(!(col.r+col.g+col.b<1e6)) col=vec3(0); o=vec4(col*a,a); }"""
FS_SHADOW = """#version 330
in vec2 lp; out vec4 o; uniform vec2 box; uniform float radius; uniform float sigma; uniform float alpha; uniform vec3 col;
vec4 erf4(vec4 x){ vec4 s=sign(x),a=abs(x); x=1.+(.278393+(.230389+.078108*(a*a))*a)*a; x*=x; return s-s/(x*x); }
void main(){ vec2 h=box*.5-radius*.18; vec4 e=erf4(vec4(lp.x+h.x,lp.x-h.x,lp.y+h.y,lp.y-h.y)*(.70710678/sigma)); float v=.25*(e.x-e.y)*(e.z-e.w); v=clamp(v,0.,1.); if(!(v>=0.)) v=0.; o=vec4(col*v*alpha,v*alpha); }"""
VS_MESH = """#version 330
uniform mat4 VP; uniform mat4 M; in vec3 p; in vec3 n; in float u; out vec3 wp; out vec3 wn; out float uu; out vec3 op; void main(){ vec4 w=M*vec4(p,1); wp=w.xyz; wn=mat3(M)*n; uu=u; op=p; gl_Position=VP*w; }"""
FS_MESH = """#version 330
in vec3 wp; in vec3 wn; in float uu; in vec3 op; out vec4 o; uniform vec3 eye; uniform vec3 base; uniform float metal; uniform float rough; uniform float alpha; uniform vec3 emis; uniform vec4 pulse; uniform vec3 pulseCol; uniform float draw; uniform float coat; uniform float occ;
""" + ENV + """
void main(){ if(uu>draw) discard; vec3 N=normalize(wn),V=normalize(eye-wp); if(dot(N,V)<0.) N=-N; float nv=clamp(dot(N,V),0.,1.); vec3 F0=mix(vec3(.045),base,metal); vec3 F=F0+(max(vec3(1.-rough),F0)-F0)*pow(1.-nv,5.);
 vec3 r=reflect(-V,N); vec3 c=env(r,rough)*F+base*(1.-metal)*env(N,1.4)*.55; c+=env(r,.05)*(.04+.96*pow(1.-nv,5.))*coat; c*=occ;
 float d=uu-pulse.x; d-=floor(d+.5)*pulse.w; float g=exp(-pow(abs(d)/max(pulse.y,1e-4),1.6)); c+=pulseCol*g*pulse.z+emis; c=clamp(c,0.,60.); if(!(c.r+c.g+c.b<1e6)) c=vec3(0); o=vec4(c*alpha,alpha); }"""
FS_TEXT = """#version 330
in vec2 uv; in vec3 wp; in vec2 lp; out vec4 o; uniform sampler2D tex; uniform vec4 crop; uniform vec3 col; uniform float alpha; uniform vec4 clip; uniform vec4 sweep; uniform vec3 sweepCol; uniform vec4 clip2;
void main(){ vec2 t=crop.xy+vec2(uv.x,1.-uv.y)*crop.zw; float a=texture(tex,t).r*alpha; float k=dot(vec4(wp,1.),clip); float w=max(fwidth(k),1e-5); a*=clamp(.5+k/w,0.,1.); k=dot(vec4(wp,1.),clip2); w=max(fwidth(k),1e-5); a*=clamp(.5+k/w,0.,1.);
 float s=exp(-pow((dot(wp.xy,sweep.xy)-sweep.z)/max(sweep.w,1e-4),2.)); vec3 c=col+sweepCol*s; o=vec4(c*a,a); }"""
FS_BG = """#version 330
in vec2 uv; out vec4 o; uniform vec3 top; uniform vec3 bot; uniform vec4 g1; uniform vec3 c1; uniform vec4 g2; uniform vec3 c2; uniform float asp;
void main(){ vec3 c=mix(bot,top,smoothstep(0.,1.,uv.y)); vec2 q=vec2(uv.x*asp,uv.y); c+=c1*exp(-dot((q-g1.xy)/g1.zw,(q-g1.xy)/g1.zw)); c+=c2*exp(-dot((q-g2.xy)/g2.zw,(q-g2.xy)/g2.zw)); o=vec4(c,1); }"""
VS_FULL = "#version 330\nin vec2 p; out vec2 uv; out vec2 lp; out vec3 wp; void main(){ uv=p*.5+.5; lp=p; wp=vec3(p,0); gl_Position=vec4(p,0,1); }"
FS_COPY = "#version 330\nin vec2 uv; out vec4 o; uniform sampler2D tex; uniform float k; void main(){ o=texture(tex,uv)*k; }"
FS_DOWN = """#version 330
in vec2 uv; out vec4 o; uniform sampler2D tex; uniform vec2 px; uniform float th; void main(){ vec3 c=vec3(0); float w=0.; for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++){ float g=exp(-float(i*i+j*j)*.35); vec3 s=texture(tex,uv+px*vec2(i,j)).rgb; if(!(s.r+s.g+s.b<1e7)) s=vec3(0); if(th>0.){ float l=max(max(s.r,s.g),s.b); s*=smoothstep(th,th*2.2,l); s=min(s,vec3(24.)); } c+=s*g; w+=g; } o=vec4(c/w,1); }"""
FS_POST = """#version 330
in vec2 uv; out vec4 o; uniform sampler2D img; uniform sampler2D b0; uniform sampler2D b1; uniform sampler2D b2; uniform sampler2D b3; uniform sampler2D b4; uniform float bloom; uniform float vig; uniform float grain; uniform float seed; uniform float fade; uniform float asp; uniform vec3 flash; uniform float ca; uniform float sat; uniform float knee;
float h(vec2 p){ vec3 q=fract(vec3(p.xyx)*.1031+seed); q+=dot(q,q.yzx+33.33); return fract((q.x+q.y)*q.z); }
void main(){ vec2 d=uv-.5; vec3 c=texture(img,uv).rgb; if(ca>0.){ c.r=texture(img,uv+d*ca).r; c.b=texture(img,uv-d*ca).b; }
 vec3 b=texture(b0,uv).rgb*.30+texture(b1,uv).rgb*.26+texture(b2,uv).rgb*.20+texture(b3,uv).rgb*.14+texture(b4,uv).rgb*.10; c+=b*bloom; c+=flash; float l=dot(c,vec3(.2126,.7152,.0722)); c=max(mix(vec3(l),c,sat),0.);
 c*=1.-vig*smoothstep(.25,1.05,length(d*vec2(asp,1.)/max(asp,1.)*1.55)); c*=fade;
 float kr=1.-knee; vec3 x=max(c-knee,0.); c=min(c,knee)+kr*(1.-exp(-x/kr*.8)); c=clamp(c,0.,1.); vec3 s=mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(.0031308,c));
 float n=h(gl_FragCoord.xy)+h(gl_FragCoord.xy+71.7)-1.; s+=n*(grain*(1.-.6*l)+.5/255.); o=vec4(s,1); }"""

class Renderer:
    def __init__(s, w, h, scale=1.0):
        s.W, s.H = int(round(w * scale)) // 2 * 2, int(round(h * scale)) // 2 * 2; s.asp = s.W / s.H; s.ctx = c = moderngl.create_standalone_context(backend="egl"); s.scale = scale
        mk = lambda v, f: c.program(vertex_shader=v, fragment_shader=f)
        s.p = dict(panel=mk(VS, FS_PANEL), shadow=mk(VS, FS_SHADOW), mesh=mk(VS_MESH, FS_MESH), text=mk(VS, FS_TEXT), bg=mk(VS_FULL, FS_BG), copy=mk(VS_FULL, FS_COPY), down=mk(VS_FULL, FS_DOWN), post=mk(VS_FULL, FS_POST))
        q = c.buffer(np.array([-1, -1, 1, -1, -1, 1, 1, 1], F32).tobytes()); s.q = {k: c.vertex_array(p, [(q, "2f", "p")]) for k, p in s.p.items() if k != "mesh"}
        tx = lambda w, h, d="f2": c.texture((max(1, w), max(1, h)), 4, dtype=d)
        s.sub = tx(s.W, s.H); s.fsub = c.framebuffer([s.sub], c.depth_renderbuffer((s.W, s.H))); s.acc = tx(s.W, s.H, "f2"); s.bgp = None; s.comp = tx(s.W, s.H); s.fcomp = c.framebuffer([s.comp]); s.comp.repeat_x = s.comp.repeat_y = False; s.facc = c.framebuffer([s.acc])
        s.bl = []; w_, h_ = s.W // 2, s.H // 2
        for i in range(5): t = tx(w_, h_); t.repeat_x = t.repeat_y = False; s.bl.append((t, c.framebuffer([t]))); w_ //= 2; h_ //= 2
        s.out = c.framebuffer([c.texture((s.W, s.H), 4)]); s.acc.repeat_x = s.acc.repeat_y = False; s.tex = {}; s.glyph = {}; s.mesh = {}; s.fonts = {}
        s.P = s.V = np.eye(4); s.eye = np.zeros(3); s.lights([]); c.enable(moderngl.BLEND); c.blend_func = moderngl.ONE, moderngl.ONE_MINUS_SRC_ALPHA; s.white = c.texture((1, 1), 4, b"\xff" * 4)
    # ------------------------------------------------ state
    def lights(s, L, amb=(.02, .02, .03), amb2=(.004, .004, .006)):
        """L: [(direction, up/u axis, half width, half height, colour, intensity)] - softboxes at infinity"""
        s.L = np.zeros((7, 4)), np.zeros((7, 4)), np.zeros((7, 4))
        for i, (d, u, hw, hh, col, k) in enumerate(L[:7]):
            d = norm(d); u = norm(np.subtract(u, np.dot(u, d) * d)); s.L[0][i] = (*d, hw); s.L[1][i] = (*u, hh); s.L[2][i] = (*col, k)
        s.amb, s.amb2 = amb, amb2; s._lt = True
    def _env(s, p):
        for n, v in zip(("Ld", "Lu", "Lc"), s.L):
            if n in p: p[n].write(v.astype(F32).tobytes())
        if "envAmb" in p: p["envAmb"].value = tuple(map(float, s.amb)); p["envAmb2"].value = tuple(map(float, s.amb2))
    def camera(s, eye, at, fov=32, up=(0, 1, 0), roll=0, focus=None, aperture=0.0, shift=(0, 0)):
        """focus: distance or point that stays sharp; aperture: lens radius in world units"""
        eye, at = np.asarray(eye, float), np.asarray(at, float); V = s.V0 = look(eye, at, up, roll); r, u, f = V[0, :3], V[1, :3], -V[2, :3]; P = persp(fov, s.asp)
        if aperture:
            fd = float(np.dot(np.subtract(focus, eye), f)) if focus is not None and not np.isscalar(focus) else (focus or float(np.linalg.norm(at - eye))); o = (r * s.lens[0] + u * s.lens[1]) * aperture
            t = math.tan(math.radians(fov) / 2) * fd; P[0, 2] = -(np.dot(o, r)) / (t * s.asp); P[1, 2] = -(np.dot(o, u)) / t; eye = eye + o; V = V.copy(); V[:3, 3] = -V[:3, :3] @ eye
        P[0, 2] += shift[0] + s.jit[0] * 2 / s.W; P[1, 2] += shift[1] + s.jit[1] * 2 / s.H; s.P, s.V, s.eye = P, V, eye; s.VP = P @ V
    def _set(s, p, **kw):
        for k, v in kw.items():
            if k in p:
                if isinstance(v, np.ndarray) and v.shape == (4, 4): p[k].write(v.T.astype(F32).tobytes())
                else: p[k].value = tuple(float(x) for x in v) if hasattr(v, "__len__") else float(v) if not isinstance(v, int) else v
    # ------------------------------------------------ assets
    def texture(s, key, img=None, srgb=True, maxs=None):
        if key in s.tex: return s.tex[key]
        im = Image.open(key) if img is None else img
        if maxs and max(im.size) > maxs: im = im.resize((round(im.width * maxs / max(im.size)), round(im.height * maxs / max(im.size))), Image.LANCZOS)
        a = np.asarray(im.convert("RGBA")).astype(F32); al = a[..., 3:] / 255          # premultiplied in sRGB space is close enough for UI edges
        d = np.dstack([a[..., :3], a[..., 3]]).astype("u1"); t = s.ctx.texture(im.size, 4, d.tobytes(), internal_format=0x8C43 if srgb else None); t.build_mipmaps(); t.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); t.anisotropy = 8; t.repeat_x = t.repeat_y = False; s.tex[key] = t; return t
    def font(s, name, px=360): return s.fonts.setdefault((name, px), ImageFont.truetype(f"/usr/share/fonts/opentype/inter/{name}.otf", px))
    def gly(s, name, ch, px=360):
        k = (name, ch, px)
        if k not in s.glyph:
            f = s.font(name, px); l, t, r, b = f.getbbox(ch, anchor="ls"); m = 24; im = Image.new("L", (max(1, r - l) + 2 * m, max(1, b - t) + 2 * m)); ImageDraw.Draw(im).text((m - l, m - t), ch, 255, font=f, anchor="ls")
            tx = s.ctx.texture(im.size, 1, im.tobytes(), alignment=1); tx.build_mipmaps(); tx.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); tx.anisotropy = 8; tx.repeat_x = tx.repeat_y = False; s.glyph[k] = (tx, (l - m) / px, (r + m) / px, (-b - m) / px, (-t + m) / px)
        return s.glyph[k]
    def layout(s, name, text, track=0.0, px=360):
        """per letter x offsets (em) with kerning, and the total width"""
        f = s.font(name, px); xs = [f.getlength(text[:i + 1]) - f.getlength(text[i]) for i in range(len(text))]; xs = [x / px + i * track for i, x in enumerate(xs)]; return xs, f.getlength(text) / px + (len(text) - 1) * track
    # ------------------------------------------------ drawing
    def bg(s, top, bot, g1=(0, 0, 1, 1), c1=(0, 0, 0), g2=(0, 0, 1, 1), c2=(0, 0, 0)):
        # layers are premultiplied, so their average can be laid over one background at the end instead of redrawing it for every sub-frame
        s.bgp = dict(top=top, bot=bot, g1=g1, c1=c1, g2=g2, c2=c2, asp=s.asp)
    def panel(s, M, size, tex=None, crop=(0, 0, 1, 1), radius=0, alpha=1, bright=1, gloss=0, rough=.25, edge=0, edge_col=(1, 1, 1), tint=(1, 1, 1), wipe=None, shade=0.0, rad4=None):
        if alpha <= .001: return
        p = s.p["panel"]; n = norm(M[:3, :3] @ np.array([0, 0, 1.0])); (tex or s.white).use(0); s._env(p)
        s._set(p, VP=s.VP, M=M, size=size, crop=crop, radius=radius, alpha=alpha, bright=bright, eye=s.eye, nrm=n, gloss=gloss, rough=rough, edge=edge, edgeCol=edge_col, tint=tint, useTex=1.0 if tex else 0.0, wipe=(*wipe, 1) if wipe else (0, 0, 0, 0), premul=0.0, shade=shade, rad4=rad4 or (-1, 0, 0, 0)); s.q["panel"].render(moderngl.TRIANGLE_STRIP)
    def shadow(s, M, size, sigma, radius=.1, alpha=.4, col=(0, 0, 0)):
        if alpha <= .001: return
        s._set(s.p["shadow"], VP=s.VP, M=M, size=(size[0] + 7 * sigma, size[1] + 7 * sigma), box=size, radius=radius, sigma=sigma, alpha=alpha, col=col); s.q["shadow"].render(moderngl.TRIANGLE_STRIP)
    def add_mesh(s, key, p, n, u=None):
        u = np.zeros(len(p)) if u is None else u; b = s.ctx.buffer(np.hstack([p, n, np.asarray(u)[:, None]]).astype(F32).tobytes()); s.mesh[key] = s.ctx.vertex_array(s.p["mesh"], [(b, "3f 3f 1f", "p", "n", "u")])
    def draw(s, key, M, base=(.5, .5, .5), metal=1.0, rough=.25, alpha=1, emis=(0, 0, 0), pulse=(0, .1, 0, 1), pulse_col=(1, 1, 1), draw=9.0, coat=0.0, occ=1.0, depth=True):
        p = s.p["mesh"]; s._env(p); s._set(p, VP=s.VP, M=M, eye=s.eye, base=base, metal=metal, rough=rough, alpha=alpha, emis=emis, pulse=pulse, pulseCol=pulse_col, draw=draw, coat=coat, occ=occ)
        if depth: s.ctx.enable(moderngl.DEPTH_TEST)
        s.mesh[key].render(moderngl.TRIANGLES)
        if depth: s.ctx.disable(moderngl.DEPTH_TEST)
    def glyph_quad(s, M, name, ch, em, col=(1, 1, 1), alpha=1, clip=(0, 0, 0, 1), clip2=(0, 0, 0, 1), sweep=(1, 0, 0, 1), sweep_col=(0, 0, 0)):
        """M places the letter's baseline origin"""
        if alpha <= .002 or ch == " ": return
        tx, l, r, b, t = s.gly(name, ch); tx.use(0); w, h = (r - l) * em, (t - b) * em; s._set(s.p["text"], VP=s.VP, M=M @ T((l + r) / 2 * em, (b + t) / 2 * em), size=(w, h), crop=(0, 0, 1, 1), col=col, alpha=alpha, clip=clip, clip2=clip2, sweep=sweep, sweepCol=sweep_col); s.q["text"].render(moderngl.TRIANGLE_STRIP)
    def clear_depth(s): s.fsub.clear(depth=1.0, color=None) if False else s.ctx.screen
    # ------------------------------------------------ frame
    def frame(s, fn, t, fps=60, samples=16, shutter=.5, seed=0):
        """fn(r, t) draws one instant and returns post settings"""
        g1, g2 = .7548776662466927, .5698402909980532; h1 = .6180339887498949; s.facc.use(); s.facc.clear(0, 0, 0, 0); post = {}; s.bgp = None
        for i in range(samples):
            j = i + .5 + (seed % 97) * 7; s.jit = ((j * g1) % 1 - .5, (j * g2) % 1 - .5); a = 2 * math.pi * ((j * h1) % 1); rr = math.sqrt((i + .5) / samples); s.lens = (rr * math.cos(a), rr * math.sin(a)); s.rnd = ((j * .7320508) % 1 - .5, (j * .2360679) % 1 - .5)
            ts = t + (i + (seed * .618 % 1)) / samples * shutter / fps; s.fsub.use(); s.fsub.clear(0, 0, 0, 0, 1.0); s.ctx.blend_func = moderngl.ONE, moderngl.ONE_MINUS_SRC_ALPHA; post = fn(s, ts) or {}
            s.facc.use(); s.ctx.blend_func = moderngl.ONE, moderngl.ONE; s.sub.use(0); s._set(s.p["copy"], k=1.0 / samples); s.q["copy"].render(moderngl.TRIANGLE_STRIP)
        s.fcomp.use(); s.fcomp.clear(0, 0, 0, 1)
        if s.bgp: s._set(s.p["bg"], **s.bgp); s.ctx.disable(moderngl.BLEND); s.q["bg"].render(moderngl.TRIANGLE_STRIP); s.ctx.enable(moderngl.BLEND)
        s.ctx.blend_func = moderngl.ONE, moderngl.ONE_MINUS_SRC_ALPHA; s.acc.use(0); s._set(s.p["copy"], k=1.0); s.q["copy"].render(moderngl.TRIANGLE_STRIP)
        s.ctx.disable(moderngl.BLEND); src = s.comp
        for k, (tx, fb) in enumerate(s.bl): fb.use(); src.use(0); s._set(s.p["down"], px=(1.0 / src.width, 1.0 / src.height), th=post.get("threshold", 1.0) if k == 0 else 0.0); s.q["down"].render(moderngl.TRIANGLE_STRIP); src = tx
        s.out.use(); p = s.p["post"]; s.comp.use(0)
        for k in range(5): s.bl[k][0].use(k + 1); p[f"b{k}"].value = k + 1
        p["img"].value = 0; s._set(p, bloom=post.get("bloom", .8), vig=post.get("vig", .25), grain=post.get("grain", .008), seed=float((seed * .1373) % 1), fade=post.get("fade", 1.0), asp=s.asp, flash=post.get("flash", (0, 0, 0)), ca=post.get("ca", 0.0), sat=post.get("sat", 1.0), knee=post.get("knee", .80)); s.q["post"].render(moderngl.TRIANGLE_STRIP); s.ctx.enable(moderngl.BLEND)
        return np.frombuffer(s.out.read(components=3, alignment=1), "u1").reshape(s.H, s.W, 3)[::-1]
