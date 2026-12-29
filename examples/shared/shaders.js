// All GLSL for the concepts. Runtime shaders stick to texture lookups plus short
// arithmetic, and the heavy noise lives in BAKE, which would be offline files on a console.
window.JShaders = (() => {
const HEAD = `#version 300 es
precision highp float; precision highp int; precision highp sampler2D;
`;
const NOISE = `
vec4 h43(vec3 p){vec4 q=fract(vec4(p.xyzx)*vec4(.1031,.1030,.0973,.1099));q+=dot(q,q.wzxy+33.33);return fract((q.xxyz+q.yzzw)*q.zywx);}
float h13(vec3 p){p=fract(p*.1031);p+=dot(p,p.zyx+31.32);return fract((p.x+p.y)*p.z);}
float vn(vec3 p){vec3 i=floor(p),f=p-i;f=f*f*f*(f*(f*6.-15.)+10.);
 return mix(mix(mix(h13(i),h13(i+vec3(1,0,0)),f.x),mix(h13(i+vec3(0,1,0)),h13(i+vec3(1,1,0)),f.x),f.y),
            mix(mix(h13(i+vec3(0,0,1)),h13(i+vec3(1,0,1)),f.x),mix(h13(i+vec3(0,1,1)),h13(i+vec3(1,1,1)),f.x),f.y),f.z);}
const mat3 RM=mat3(0.,.8,.6,-.8,.36,-.48,-.6,-.48,.64);
float fbm(vec3 p,int n){float a=.5,s=0.,w=0.;for(int i=0;i<n;i++){s+=a*vn(p);w+=a;p=RM*p*2.03+7.1;a*=.5;}return s/w;}
float ridge(vec3 p,int n){float a=.5,s=0.,w=0.;for(int i=0;i<n;i++){float v=1.-abs(vn(p)*2.-1.);s+=a*v*v;w+=a;p=RM*p*2.07+3.7;a*=.5;}return s/w;}
`;
const BAKE = (kind,close) => HEAD + `#define KIND ${kind}
#define CLOSE ${close?1:0}
` + (close?NOISE.replace('float fbm(vec3 p,int n){','float fbm(vec3 p,int n){n+=2;').replace('float ridge(vec3 p,int n){','float ridge(vec3 p,int n){n+=2;'):NOISE) + `
in vec2 uv; out vec4 o; uniform int pass; uniform float eps,Th; uniform vec3 V0,A0,B0;
vec3 swirl(vec3 p,vec3 c,float r,float k){float d=distance(p,c)/r;float a=k*exp(-d*d);float s=sin(a),q=cos(a);return p*q+cross(c,p)*s+c*dot(c,p)*(1.-q);}
float craters(vec3 p,float s,float dens){vec3 q=p*s,i=floor(q),f=q-i;float h=0.;
 for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)for(int z=-1;z<=1;z++){vec3 g=vec3(x,y,z);vec4 r=h43(i+g);
  if(r.w>dens)continue;float R=.1+.38*pow(r.w/dens,2.);float d=length(f-g-r.xyz)/R;
  if(d<2.2){float b=d<1.?-(1.-d*d)*.75:0.;h+=R*(b+.34*exp(-(d-1.)*(d-1.)*22.)+.05*exp(-(d-1.)*3.)*step(1.,d));}}
 return h/s;}
vec2 cell(vec3 p){vec3 i=floor(p),f=p-i;float a=9.,b=9.;
 for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)for(int z=-1;z<=1;z++){vec3 g=vec3(x,y,z);float d=length(g+h43(i+g).xyz-f);
  if(d<a){b=a;a=d;}else b=min(b,d);}return vec2(a,b-a);}
struct S{float h;vec3 c;float em,gl,cl;};
#if KIND==0
const vec3 EYE=vec3(.940,.342,0.);
S surf(vec3 p){S s;vec3 p0=p;
 p=swirl(p,EYE,.23,5.5);
 for(int i=0;i<9;i++){vec4 r=h43(vec3(i,3,7));float a=r.x*6.283,l=(r.y-.5)*1.5;p=swirl(p,vec3(cos(l)*cos(a),sin(l),cos(l)*sin(a)),.035+.06*r.z,4.*(r.w>.5?1.:-1.));}
 vec3 w=vec3(fbm(p*5.,5),fbm(p*5.+19.,5),fbm(p*5.+41.,5))-.5;
 vec3 q=p+w*vec3(.16,.05,.16);
 vec3 w2=vec3(fbm(q*vec3(14,22,14),5),fbm(q*vec3(14,22,14)+9.,5),0)-.5;
 float y=q.y+w2.y*.035;
 float band=fbm(vec3(1.3,y*9.,4.),3)*.65+.35*vn(vec3(2.,y*31.,8.));
 float fil=fbm(vec3(q.xz*5.,y*46.).xzy+w2*3.,7);
 float v=band*.72+fil*.4-.04;
 vec3 c=mix(vec3(.15,.035,.02),vec3(.42,.16,.07),smoothstep(.28,.46,v));
 c=mix(c,vec3(.62,.42,.25),smoothstep(.44,.56,v));c=mix(c,vec3(.80,.70,.56),smoothstep(.55,.72,v));
 c=mix(c,vec3(.22,.20,.20),smoothstep(.55,.95,abs(p0.y))*.75);c=mix(c,c*vec3(.86,.62,.52),.55);
 float d=distance(p0,EYE);float n=fbm(p*vec3(9,30,9)+4.,6);
 c=mix(c,mix(vec3(.24,.03,.015),vec3(.72,.27,.10),n),smoothstep(.25,.12,d)*.9);
 c=mix(c,vec3(.80,.62,.45)*(.7+.6*n),exp(-pow((d-.225)/.022,2.))*.65);
 c*=(.62+.70*fil)*.46;
 s.h=(fil*.6+band*.5)*.012;s.c=c;s.em=0.;s.gl=0.;s.cl=smoothstep(.55,.8,fbm(p*vec3(6,40,6)+30.,6));return s;}
#elif KIND==1
S surf(vec3 p){S s;vec3 w=vec3(fbm(p*2.1,5),fbm(p*2.1+13.,5),fbm(p*2.1+29.,5))-.5;
 float c0=fbm(p*1.7+w*1.5+2.,9);float land=smoothstep(.495,.515,c0);
 float r=ridge(p*7.+w*2.,8);float det=fbm(p*38.,6);
 float cr=craters(p,5.,.16)+craters(p+3.,13.,.12);
 float h=land*(max(c0-.5,0.)*.22+r*.035*smoothstep(.5,.6,c0)+det*.008)+cr*land*.35;
 vec3 g=mix(vec3(.13,.105,.085),vec3(.30,.235,.17),smoothstep(.35,.7,det*.6+r*.4));
 g=mix(g,vec3(.40,.37,.34),smoothstep(.55,.75,r)*.5);
 g=mix(g,vec3(.045,.038,.035),smoothstep(.45,.65,fbm(p*6.+50.,6)));
 s.c=mix(vec3(.012,.018,.022)+.02*vec3(.6,.9,.8)*smoothstep(.44,.5,c0),g,land);
 float coast=smoothstep(.49,.515,c0)*smoothstep(.62,.53,c0);
 float city=smoothstep(.52,.72,fbm(p*9.+70.,4))*coast;
 float grid=pow(ridge(p*52.,4),5.)*2.+pow(vn(p*230.),7.)*3.;
 float fire=smoothstep(.60,.70,fbm(p*4.+90.,5))*pow(ridge(p*24.+w*4.,6),4.)*1.6;
 s.em=clamp(city*grid*1.3+fire*land,0.,1.);s.gl=(1.-land);s.h=h;
 vec3 q=p;for(int i=0;i<10;i++){vec4 k=h43(vec3(i,11,5));float a=k.x*6.283,l=(k.y-.5)*2.;q=swirl(q,vec3(cos(l)*cos(a),sin(l),cos(l)*sin(a)),.1+.2*k.z,3.2*sign(l));}
 vec3 cw=vec3(fbm(q*3.,6),fbm(q*3.+7.,6),fbm(q*3.+15.,6))-.5;
 float c=fbm(q*vec3(2.6,4.4,2.6)+cw*2.4,9);s.cl=smoothstep(.47,.72,c)*(.55+.6*fbm(q*22.+cw*6.,6));return s;}
#elif KIND==2
S surf(vec3 p){S s;vec3 w=vec3(fbm(p*4.,6),fbm(p*4.+5.,6),fbm(p*4.+9.,6))-.5;
 vec3 q=p+w*.32;vec2 a=cell(q*2.6),b=cell(q*7.+4.),c=cell(q*19.+8.);
 float near=smoothstep(1.7,.35,distance(p,normalize(vec3(.94,.34,0.))));
 float heat=smoothstep(.30,.62,fbm(p*2.3+20.,5)+near*.32);
 float k1=smoothstep(.085,.0,a.y),k2=smoothstep(.07,.0,b.y)*heat,k3=smoothstep(.09,.0,c.y)*heat*heat;
 float r=ridge(p*9.+w*3.,8),d=fbm(p*46.,6);
 s.h=r*.035+d*.010+craters(p,7.,.3)*.5-k1*.028-k2*.012;
 vec3 col=mix(vec3(.040,.034,.032),vec3(.17,.135,.115),smoothstep(.3,.75,r*.5+d*.5));
 col=mix(col,vec3(.24,.20,.18),smoothstep(.6,.8,d)*.5);
 s.c=mix(col,vec3(.02),max(k1,k2)*.8);
 s.em=clamp(pow(k1,1.6)*(.25+.9*heat)+k2*.8+k3*.4,0.,1.)*smoothstep(.2,.6,fbm(p*13.,4)+near*.3);
 s.gl=0.;s.cl=smoothstep(.55,.8,fbm(p*vec3(3,5,3)+w*4.,7))*.6;return s;}
#elif KIND==3
S surf(vec3 p){S s;vec3 w=vec3(fbm(p*3.,5),fbm(p*3.+5.,5),fbm(p*3.+9.,5))-.5;vec3 q=p+w*.13;
 // two old overlapping impact basins and a long fracture, nothing symmetrical
 vec3 b1=normalize(vec3(.80,.34,.50)),b2=normalize(vec3(.55,-.62,-.56));float d1=length(q-b1),d2=length(q-b2);
 float so=smoothstep(.62,.40,d1)+smoothstep(.36,.24,d2)*.8;float rim=exp(-pow((d1-.60)/.05,2.))+.5*exp(-pow((d1-.80)/.04,2.))+exp(-pow((d2-.36)/.035,2.));
 float cg=dot(q,normalize(vec3(-.25,.55,-.8)))+.05*w.y;float gash=exp(-pow(cg/.012,2.))*smoothstep(-.2,.3,p.x);
 float cr=craters(p,3.,.35)*.8+craters(p+9.,7.,.5)+craters(p+3.,17.,.6)+craters(p+5.,41.,.65)+craters(p+1.,95.,.6);
 float d=fbm(p*60.,6),m=fbm(p*2.2+w*2.+4.,7);
 s.h=cr*.75+d*.004+ridge(p*6.,7)*.012-so*.035+rim*.022-gash*.03;
 vec3 c=mix(vec3(.19,.17,.15),vec3(.52,.475,.41),smoothstep(.3,.7,m*.65+d*.35));
 c*=1.-.42*clamp(so*(.6+.6*m)+gash*.6,0.,1.);
 float ray=0.;for(int i=0;i<4;i++){vec4 k=h43(vec3(i,2,9));float a=k.x*6.283,l=(k.y-.5)*2.2;vec3 c0=vec3(cos(l)*cos(a),sin(l),cos(l)*sin(a));vec3 t=p-c0;float D=length(t);
  ray+=smoothstep(.55,.0,D)*pow(vn(normalize(t)*9.+float(i)*7.),4.)*2.;}
 s.c=c+vec3(.20,.18,.15)*min(ray,1.)*(.4+d);s.em=0.;s.gl=0.;s.cl=0.;return s;}
#elif KIND==4
S surf(vec3 p){S s;vec3 w=vec3(fbm(p*3.,6),fbm(p*3.+5.,6),fbm(p*3.+9.,6))-.5;vec3 q=p+w*.42;
 float sick=smoothstep(.40,.62,fbm(p*1.9+33.,6));
 float v1=1.-abs(fbm(q*3.2,5)*2.-1.),v2=1.-abs(fbm(q*8.+11.,5)*2.-1.),v3=1.-abs(fbm(q*21.+17.,4)*2.-1.);
 float V1=smoothstep(.945,.995,v1),V2=smoothstep(.93,.99,v2)*sick,V3=smoothstep(.92,.99,v3)*sick;
 vec2 t=cell(q*8.);float pus=smoothstep(.42,.1,t.x)*sick*step(.55,vn(floor(q*8.)));
 float r=ridge(p*8.+w*3.,8),d=fbm(p*55.,6);
 s.h=r*.022*(1.-sick*.6)+d*.006+V1*.022+V2*.010+V3*.004+pus*.032+craters(p,6.,.3)*.35*(1.-sick);
 vec3 a=mix(vec3(.07,.062,.06),vec3(.25,.215,.19),r*.6+d*.4);
 vec3 b=mix(vec3(.075,.022,.022),vec3(.30,.135,.11),fbm(q*17.,6));
 vec3 c=mix(a,b,sick);c=mix(c,vec3(.20,.03,.03),max(V1,V2)*.7);c=mix(c,vec3(.52,.40,.29),pus*.6);
 s.c=c;s.em=clamp(V1*.55*(.3+sick)+V2*.6+V3*.35+pus*.25,0.,1.);s.gl=sick*.35;
 s.cl=smoothstep(.52,.78,fbm(p*vec3(3,4.5,3)+w*3.,8))*.7;return s;}
#else
S surf(vec3 p){S s;vec3 w=vec3(fbm(p*1.6,6),fbm(p*1.6+5.,6),fbm(p*1.6+9.,6))-.5;
 vec3 ax=normalize(vec3(.3,.8,.45));float lat=abs(dot(p,ax)+w.x*.35);
 float band=exp(-lat*lat*9.);float n=fbm(p*2.6+w*2.6,9),d=ridge(p*3.4+w*3.,9);
 float dust=smoothstep(.42,.72,fbm(p*4.2+w*3.4+12.,9));
 float g=band*(.25+n)*(1.-dust*.88);
 s.c=vec3(g*.6,smoothstep(.45,.85,n*.6+d*.45)*.75,pow(d,3.)*smoothstep(.4,.75,n));s.h=0.;s.em=0.;s.gl=0.;s.cl=g*(vn(p*300.)*.5+.5);return s;}
#endif
void main(){vec3 p;
#if CLOSE
 vec2 q=(uv*2.-1.)*Th;float th=length(q);p=normalize(V0*cos(th)+(th>1e-5?(A0*q.x+B0*q.y)/th*sin(th):vec3(0)));
#else
 float l=(uv.x-.5)*6.2831853,a=(uv.y-.5)*3.14159265,ca=cos(a);p=vec3(ca*cos(l),sin(a),ca*sin(l));
#endif
 S s=surf(p);
#if CLOSE
 // detail only worth having up close
 {float g1=vn(p*620.),g2=vn(p*1400.);
#if KIND==3
 s.h+=craters(p+2.,210.,.60)*.55+craters(p+6.,430.,.55)*.45;float fr=smoothstep(.55,.85,fbm(p*90.,4));s.c*=.86+.18*g1+.10*g2;s.c=mix(s.c,s.c*1.22,fr*.5);
#elif KIND==2
 s.h+=craters(p+4.,120.,.35)*.35+(g1*.6+g2*.4)*.0011;s.c*=.80+.26*g1+.16*g2;
#elif KIND==1
 {float mt=ridge(p*46.,5);s.h+=(1.-s.gl)*(mt*.0042+(g1*.6+g2*.4)*.0006);s.c*=mix(1.,.78+.30*mt+.14*g1,1.-s.gl);s.cl=clamp(s.cl*(.80+.42*fbm(p*150.,4)),0.,1.);}
#elif KIND==4
 {vec2 pc=cell(p*150.);s.h+=(smoothstep(.0,.30,pc.y)*.0011+(g1*.6+g2*.4)*.0008);s.c*=.70+.34*smoothstep(.0,.35,pc.y)+.16*g1;}
#else
 {float wsp=fbm(vec3(p.x*46.,p.y*150.,p.z*46.),5);s.c*=.86+.28*wsp;s.h+=wsp*.0010;}
#endif
 }
#endif
 if(pass==0){o=vec4(sqrt(clamp(s.c,0.,1.)),clamp(s.cl,0.,1.));return;}
 vec3 E=normalize(vec3(-p.z,0.,p.x)+1e-6),N=normalize(vec3(0,1,0)-p*p.y+1e-6);
#if CLOSE
 vec3 pE=normalize(p+E*eps),pN=normalize(p+N*eps);float f0=vn(p*620.)*.0005;
#endif
 vec2 g=vec2(surf(normalize(p+E*eps)).h-s.h,surf(normalize(p+N*eps)).h-s.h)/eps;
 g=g/(1.+length(g)*.6);
 o=vec4(clamp(.5-g*.5,0.,1.),s.em,s.gl);}
`;
const VS_FS = HEAD + `out vec2 uv;void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=p;gl_Position=vec4(p*2.-1.,0,1);}`;
const RAY = `uniform vec3 cR,cU,cF,cP;uniform vec2 tn;`;
const OCC=`uniform vec4 occ;float hid(vec3 d){if(occ.w<=0.)return 0.;float a=acos(clamp(dot(d,occ.xyz),-1.,1.));float n=fbm(d*3.1+4.,4)*.62+fbm(d*11.,3)*.12;return smoothstep(.03,-.02,a-occ.w*(.45+n*1.25));}`;
const SKY = HEAD + NOISE + OCC + `in vec2 uv;out vec4 o;uniform sampler2D T0;uniform vec3 L,tintA,tintB;` + RAY + `
void main(){vec2 n=uv*2.-1.;vec3 d=normalize(cF+cR*n.x*tn.x+cU*n.y*tn.y);
 float u=atan(d.z,d.x)/6.2831853+.5;vec2 q=vec2(u,asin(clamp(d.y,-1.,1.))/3.14159265+.5);
 vec4 t=textureLod(T0,q,0.);t.rgb*=t.rgb;
 vec3 c=vec3(.62,.55,.50)*t.r*.16+tintA*t.g*t.g*.30+tintB*t.b*.35+vec3(.5,.45,.42)*t.a*t.r*.3;
 float s=max(dot(d,L),0.);
 c*=1.-.96*hid(d);
 c+=vec3(1.,.72,.5)*(pow(s,9000.)*160.+pow(s,900.)*1.6+pow(s,60.)*.10+pow(s,8.)*.018);
 o=vec4(c+.0012,1);}`;
const PLANET = HEAD + NOISE + `in vec2 uv;out vec4 o;uniform sampler2D T0,T1;` + RAY + `
uniform vec3 C,L,atm,emA,emB,sunC;uniform float R,H,aStr,time,px,relief,eyeOpen;uniform vec2 spin,gaze;uniform int kind;uniform vec3 bP,bC;uniform vec4 hit;uniform sampler2D T6,T7;uniform vec3 V0,A0,B0;uniform float Th;uniform float hx,eyes,lit;uniform vec3 pit;uniform vec4 shade;uniform float ring,cloudAmt,fSpec,fSSS;uniform sampler2D T2;
vec3 toObj(vec3 v){return vec3(spin.x*v.x+spin.y*v.z,v.y,-spin.y*v.x+spin.x*v.z);}
vec3 toW(vec3 v){return vec3(spin.x*v.x-spin.y*v.z,v.y,spin.y*v.x+spin.x*v.z);}
const vec3 BC=vec3(.94*.98,.34*.98,0.);
float cut(vec3 p){vec3 d=p-(kind==3?-BC:BC);float r=length(d);vec3 n=d/max(r,1e-4);
 float b=vn(n*3.2+3.)*.55+vn(n*8.)*.25+vn(p*22.)*.12+vn(p*55.)*.05;return (kind==3?.62:.40)+.36*b-r;}
vec2 euv(vec3 p){return vec2(atan(p.z,p.x)/6.2831853+.5,asin(clamp(p.y,-1.,1.))/3.14159265+.5);}
vec4 tx(sampler2D t,vec2 q){vec2 a=dFdx(q),b=dFdy(q);a.x-=floor(a.x+.5);b.x-=floor(b.x+.5);return textureGrad(t,q,a,b);}
vec2 cuv(vec3 p){float c=clamp(dot(p,V0),-1.,1.),th=acos(c),s=sqrt(max(1.-c*c,1e-8));return vec2(dot(p,A0),dot(p,B0))/s*th/Th*.5+.5;}
float ringD(float r,float fw){if(r<1.32||r>2.35)return 0.;float a=mix(vn(vec3(r*34.,1.,1.)),.5,clamp(fw*22.,0.,1.))*.6+mix(vn(vec3(r*120.,2.,1.)),.5,clamp(fw*90.,0.,1.))*.4;
 return smoothstep(1.32,1.42,r)*smoothstep(2.35,2.2,r)*smoothstep(.22,.75,a)*(1.-.85*smoothstep(.02,.0,abs(r-1.86)));}
void main(){vec2 n=uv*2.-1.;vec3 rd=normalize(cF+cR*n.x*tn.x+cU*n.y*tn.y);vec3 ro=(cP-C)/R;
 float b=dot(ro,rd),rr=dot(ro,ro),cl2=rr-b*b,dm=sqrt(max(cl2,0.));float Ra=1.+H*7.;
 float pw=max(-b,.01)*px;float cov=b<0.?clamp((1.-dm)/pw+.5,0.,1.):0.;
 vec4 rc=vec4(0);float rt=1e9;
 if(ring>0.){rt=-ro.y/rd.y;vec3 q=ro+rd*rt;float r=length(q.xz);if(rt>0.){float fw=rt*px/max(abs(rd.y),.02);float d=1.-exp(-ringD(r,fw)*.55/max(abs(rd.y),.10));
   float sh=dot(q,L);float sd=length(q-L*sh);float lit=sh<0.?smoothstep(.98,1.03,sd):1.;
   float ph=.35+1.5*pow(max(dot(rd,L),0.),6.);
   float gr=.65+.7*mix(vn(vec3(q.xz*90.,3.)),.5,clamp(fw*70.,0.,1.));rc=vec4(vec3(.60,.47,.36)*sunC*lit*ph*gr*.55,1.)*d*ring;}else rt=1e9;}
 if(dm>Ra||b>0.){if(rc.a<=.001)discard;o=rc;return;}
 float t=-b-sqrt(max(1.-cl2,0.));float tS=t;vec3 P=ro+rd*t;vec3 N=normalize(P);
 vec3 pO=toObj(N);vec2 q=euv(pO);
 vec4 A=tx(T0,q),B=tx(T1,q);float cw=0.;if(Th>0.){vec2 k=cuv(pO),ka=dFdx(k),kb=dFdy(k);float far_=length(k-.5)*2.;cw=smoothstep(.985,.93,far_);if(cw>0.){A=mix(A,textureGrad(T6,k,ka,kb),cw);B=mix(B,textureGrad(T7,k,ka,kb),cw);}}bool inner=false;vec3 col=vec3(0);
 float mu=dot(N,L);
 if((kind==2||kind==3)&&cov>0.){vec3 oO=toObj(ro),dO=toObj(rd),LO=toObj(L);
  if(cut(pO)>0.){inner=true;float t1=-b+sqrt(max(1.-cl2,0.));float st=(t1-t)/40.,s=t;bool hit=false;
   for(int i=0;i<40;i++){s+=st;if(cut(oO+dO*s)<0.){hit=true;break;}}
   if(!hit)cov=0.;else{float lo=s-st;for(int i=0;i<5;i++){float m=(lo+s)*.5;if(cut(oO+dO*m)<0.)s=m;else lo=m;}
    t=s;vec3 p=oO+dO*s;vec2 e=vec2(.004,0);float c0=cut(p);
    vec3 g=normalize(vec3(cut(p+e.xyy)-c0,cut(p+e.yxy)-c0,cut(p+e.yyx)-c0));
    float dep=1.-length(p);float str=vn(vec3(length(p)*34.+vn(p*6.)*3.,1.,2.));
    float open=smoothstep(-.02,.12,cut(p+LO*.10))*.7+.3*smoothstep(0.,.1,cut(p+LO*.25));
    vec3 rock=mix(vec3(.05,.04,.036),vec3(.22,.16,.125),str);
    col=rock*max(dot(g,LO),0.)*open*sunC;
    float crack=1.-abs(vn(p*11.+vn(p*5.)*2.)*2.-1.);crack=pow(crack,5.);float cr2=pow(1.-abs(vn(p*29.)*2.-1.),5.);
    float heat=smoothstep(.10,.62,dep);
    if(kind==3){vec3 q3=normalize(p+BC*.35);float an=atan(q3.y,q3.z);float rb=abs(sin(an*8.+vn(p*3.)*.9));float arch=pow(rb,.55);float lay=.5+.5*sin(length(p.yz)*46.+vn(p*8.)*2.);
     col=mix(vec3(.012,.010,.010),vec3(.42,.35,.27)*(.55+.45*lay),arch)*(.10+.9*max(dot(g,LO),0.)*open)*sunC*.8*smoothstep(1.05,.25,dep);col+=vec3(.20,.16,.11)*pow(max(dep-.45,0.),2.)*(.7+.3*sin(time*1.3))*(.4+lay);}
    if(kind==2){float hot=heat*heat*1.5*(.35+.65*vn(p*7.+time*.03))+(crack+.5*cr2)*smoothstep(.03,.3,dep)*.9;
    hot*=.85+.15*sin(time*.7+dep*9.);
    col+=mix(emA,emB,clamp(hot*.55,0.,1.))*hot*hot*1.5;hot*=1.;col*=1.-.97*hx;col+=rock*emA*heat*1.4*(1.-hx);col+=emA*hx*pow(clamp(1.-abs(dep-.16)*7.,0.,1.),3.)*1.4;}}
   }}
 if(!inner&&cov>0.){
  A.rgb*=A.rgb;vec3 E=normalize(vec3(-pO.z,0.,pO.x)+1e-5),Nn=cross(pO,E);vec2 g=(B.xy*2.-1.)*relief;
  Nn=vec3(0,1,0)-pO*pO.y;Nn/=max(length(Nn),1e-3);
  float swell=0.,seam=0.;if(kind==4&&eyes>0.){vec3 vf=normalize(toObj(ro)),vr=normalize(cross(vec3(0,1,0),vf)),vu=cross(vf,vr),gr=vec3(0);float en=smoothstep(0.,.12,eyes)*smoothstep(1.,.86,eyes);
   for(int i=0;i<9;i++){float s=eyes*2.5-1.15-float(i)*.115,wd=mix(.125,.045,float(i)/8.);vec3 bc=normalize(vf+vr*s+vu*(.12+.20*sin(s*4.2+1.)-.12*s));vec3 d=pO-bc;float h=exp(-dot(d,d)/(wd*wd))*en;swell+=h;gr+=-2.*d/(wd*wd)*h*wd;}
   gr*=.62;g-=vec2(dot(gr,E),dot(gr,Nn));seam=smoothstep(.16,.34,swell)*smoothstep(.62,.36,swell);g*=1.-.45*smoothstep(.4,1.,swell);}
  vec3 nO=normalize(pO+E*g.x+Nn*g.y);vec3 Nw=toW(nO);vec3 LO=toObj(L);
  float wrap=aStr>0.?.10:.0;
  float nl=max((dot(Nw,L)+wrap*.4)/(1.+wrap*.4),0.)*smoothstep(-.10-wrap,.10,mu);nl*=1.-.90*smoothstep(.062,.050,abs(dot(N,shade.xyz)-shade.w));
  vec3 sunCol=sunC*mix(vec3(1.,.42,.18),vec3(1),smoothstep(-.05,.38,mu+(aStr>0.?0.:1.)));
  float sh=1.;
  if(ring>0.&&L.y*N.y<0.){float k=-N.y/L.y;sh=exp(-ringD(length((N+L*k).xz),.004)*.75/max(abs(L.y),.1))*.92+.08;}
  vec3 bolt=vec3(0);vec3 alb=A.rgb;float em=B.b;{float fw=length(fwidth(pO)),k1=Th>0.?900.:170.,k2=Th>0.?2100.:430.,d1=mix(vn(pO*k1),.5,clamp(fw*k1*.8,0.,1.)),d2=mix(vn(pO*k2),.5,clamp(fw*k2*.8,0.,1.));alb*=kind==0?.94+.12*d1:.74+.32*d1+.20*d2;nl*=1.-(kind==0?.0:.22)*(1.-d2);}float ny=dot(N,-rd);
  if(kind==0){
   vec3 EY=vec3(.940,.342,0.);vec3 T=vec3(0,0,1),U=cross(T,EY);vec2 e=vec2(dot(pO,T),dot(pO,U))*step(0.,dot(pO,EY))*mix(1.,.62,max(eyeOpen,pit.x))*.80;
   if(dot(pO,EY)>.8){float an=atan(e.y,e.x);float r=length(e/vec2(1.,.88));
    float fib=vn(vec3(cos(an)*9.,sin(an)*9.,r*16.))*.6+vn(vec3(cos(an)*30.,sin(an)*30.,r*22.))*.4;
    float ir=smoothstep(.150,.128,r)*eyeOpen;
    vec3 iris=mix(vec3(.30,.05,.01),vec3(.95,.46,.12),pow(fib,1.6))*smoothstep(.02,.09,r);iris*=1.-.75*smoothstep(.10,.145,r);
    if(pit.x>0.){vec3 LO2=toObj(L);vec2 sd=normalize(vec2(dot(LO2,T),dot(LO2,U))+1e-4);float dp=smoothstep(.175,.03,r)*pit.x,wl=smoothstep(.175,.13,r)*smoothstep(.05,.12,r)*pit.x;float terr=.75+.5*vn(vec3(cos(an)*7.,sin(an)*7.,r*70.-time*.15));alb*=1.-.965*dp;alb+=vec3(.42,.27,.16)*wl*terr*max(dot(-e/max(length(e),1e-3),-sd),0.)*.9;
     float rr=length(e);vec2 m=mat2(.93,.36,-.36,.93)*e/max(pit.z,.1);m.y+=.35*m.x*m.x*6.-.012;float hw=.026*smoothstep(.115,.02,abs(m.x))+.006*vn(vec3(m*70.,1.));float body=smoothstep(hw+.010,hw-.004,abs(m.y))*smoothstep(.120,.100,abs(m.x));float veil=.80+.20*smoothstep(.35,.7,fbm(vec3(e*34.,2.+pit.z),4));vec2 src=e-vec2(.030,.022);bolt=pit.y*vec3(.55,.68,1.)*(exp(-dot(src,src)*300.)*.75+exp(-rr*rr*110.)*.28)*(1.-body*veil)*(.45+.9*vn(vec3(e*55.,3.)))*smoothstep(.19,.12,rr);}
    alb=mix(alb,iris,ir*.92);
    vec2 pe=e-gaze*.03;float wd=.020+.012*sin(time*.23);float slit=length(pe/vec2(mix(wd,.112,eyes),mix(.100,.118,eyes)));
    slit+=(fib-.5)*.10*eyes;
    alb*=1.-.99*ir*smoothstep(1.15,.8,slit);
    em+=ir*.16*exp(-pow((slit-1.25)*2.2,2.))+ir*.05*fib;
    float lid=smoothstep(.13,.24,r);alb*=mix(1.,.55+.45*lid,eyeOpen*.6);}
  }
  float c=0.;
  if(cloudAmt>0.){vec2 cq=q+vec2(time*.00035,0.);c=tx(T0,cq).a;float ro_=time*.0022,cr_=cos(ro_),sr_=sin(ro_);vec3 pc=vec3(cr_*pO.x-sr_*pO.z,pO.y,sr_*pO.x+cr_*pO.z),lc=LO-pO*dot(LO,pO);lc=vec3(cr_*lc.x-sr_*lc.z,lc.y,sr_*lc.x+cr_*lc.z);vec3 ps=normalize(pc+lc*.016);
   float cs=textureLod(T0,vec2(euv(ps)),1.).a;if(Th>0.){vec2 k=cuv(pc),ka=dFdx(k),kb=dFdy(k);float w2=smoothstep(.985,.93,length(k-.5)*2.);if(w2>0.){c=mix(c,textureGrad(T6,k,ka,kb).a,w2);cs=mix(cs,textureLod(T6,cuv(ps),1.).a,w2);}}c*=cloudAmt;cs*=cloudAmt;nl*=1.-cs*.75*(1.-c);
   float cd=clamp(.75+(c-cs)*1.1,.25,1.5);
   alb=mix(alb,(kind==4?vec3(.32,.13,.11):kind==2?vec3(.13,.10,.09):vec3(.50,.46,.42))*cd,c);
   nl=mix(nl,max(mu+.04,0.)*smoothstep(-.1,.12,mu),c*.8);}
  col=alb*nl*sh*sunCol;
  if(B.a>.02){vec3 hv=normalize(L-rd);vec3 nn=normalize(mix(N,Nw,.35));float sp=pow(max(dot(nn,hv),0.),90.)*1.4+pow(max(dot(nn,hv),0.),14.)*.07;
   float f=.04+.96*pow(1.-max(ny,0.),5.);col+=fSpec*sunCol*sp*B.a*(1.-c)*smoothstep(0.,.15,mu)*(.4+2.*f)*.5;
   vec3 rf=reflect(rd,nn);vec3 e=textureLod(T2,vec2(atan(rf.z,rf.x)/6.2831853+.5,asin(clamp(rf.y,-1.,1.))/3.14159+.5),4.).rgb;col+=fSpec*e*e*f*B.a*(1.-c)*.35;}
  {vec3 l=(bP-C)/R-P;float d2=dot(l,l);col+=alb*bC/(R*R)*max(dot(Nw,l/sqrt(d2)),0.)/(.004+d2);}
  if(kind==4)col+=fSSS*alb*vec3(1.,.10,.05)*exp(-pow((mu+.06)*7.,2.))*sunC*.45;
  float night=1.;float pul=1.;
  if(kind==1){night=smoothstep(.18,-.12,mu);pul=.7+.6*vn(vec3(q*220.,time*1.3));}
  if(kind==4){float hb=fract(time*.42);pul=.55+.9*(exp(-pow((hb-.12)*11.,2.))+.6*exp(-pow((hb-.36)*11.,2.)))*(.6+.4*sin(pO.y*7.+pO.x*5.));}
  if(kind==2)pul=.75+.5*vn(vec3(q*60.,time*.35));
  em*=1.-c*.8;
  if(kind==1&&hx>0.){vec3 v0=normalize(ro),side=normalize(cross(v0,vec3(0.,1.,0.)));vec3 pc=normalize(mix(normalize(v0*.45-side*.75+vec3(0.,.55,0.)),v0,hx));float dd=distance(N,pc)+(vn(pO*9.)-.5)*.14;float wn=mix(.34,.22,hx);float pt=smoothstep(wn,wn*.55,dd)*lit;float grid=pow(ridge(pO*22.,4),4.)*1.5+pow(vn(pO*170.),5.)*2.2*smoothstep(.45,.65,vn(pO*16.));em=pt*clamp(grid,0.,1.);night=mix(night,1.,.8*pt);}
  if(kind==1||kind==0)for(int i=0;i<3;i++){float tt=time*.75+float(i)*.37,ce=floor(tt),ft=fract(tt);vec4 q4=h43(vec3(ce,float(i)*7.,float(kind)+2.));vec3 ld=normalize(q4.xyz-.5);float d=distance(pO,ld);float fl=step(.4,q4.w)*exp(-ft*7.)*(.55+.45*sin(ft*64.));col+=vec3(.55,.68,1.)*fl*exp(-d*d*210.)*(.15+1.6*pow(vn(pO*34.+ce),2.))*smoothstep(.25,-.1,mu)*1.5;}
  if(kind==2)em*=1.-hx;if(kind==4){pul*=1.-.92*hx;em=max(em*(1.-.8*smoothstep(.3,.9,swell)),0.);col+=vec3(.9,.10,.02)*seam*pow(ridge(pO*15.,4),3.)*1.6;alb*=1.-.35*smoothstep(.3,.9,swell);}
  col+=mix(emA,emB,em*em)*em*em*night*pul*(kind==1?1.5*(.35+1.3*vn(pO*310.)):kind==0?2.5:4.5);
  col+=alb*atm*.004+bolt*2.6;
  if(hit.w>=0.){float an=acos(clamp(dot(N,hit.xyz),-1.,1.));float n=vn(pO*26.)*.6+vn(pO*70.)*.4,fr=.60*pow(hit.w/5.,.42);float rg=exp(-pow((an-fr)*34.,2.))*exp(-hit.w*.55);float in_=smoothstep(fr,fr*.2,an)*exp(-hit.w*.38);
   col+=vec3(1.,.36,.08)*(rg*(1.5+4.*n)+in_*pow(n,2.5)*6.)+vec3(1.,.75,.45)*exp(-an*an*(26.+hit.w*30.))*exp(-hit.w*1.4)*7.;col*=1.-.5*in_*(1.-n);}}
 // single-scattering atmosphere
 vec3 sc=vec3(0);float od=0.;
 if(aStr>0.){float ha=sqrt(max(Ra*Ra-cl2,0.));float t0=max(-b-ha,0.),t1=cov>.5?tS:-b+ha;float ds=(t1-t0)/10.;
  float j=h13(vec3(gl_FragCoord.xy,fract(time)*91.));vec3 be=atm*aStr;
  for(int i=0;i<10;i++){vec3 p=ro+rd*(t0+ds*(float(i)+.25+.5*j));float r=length(p);float d=exp(-max(r-1.,0.)/H);float m=dot(p/r,L);
   float su=smoothstep(-.20,.12,m);vec3 tr=exp(-(1.35-atm)*aStr*H*d*1.6/(max(m,0.)+.10));
   od+=d*ds;sc+=d*ds*su*tr*exp(-be*od*.7);}
  float g=dot(rd,L);sc*=be*sunC*(.42+.30*g*g+.9*pow(max(g,0.),10.));
  if(kind==4)sc+=be*od*emA*.05;
  if(kind==1){float dk=smoothstep(.10,-.25,dot(normalize(ro+rd*(-b)),L));sc+=dk*(vec3(.30,.42,.10)*exp(-pow((dm-1.0145)/.0030,2.))*.16+vec3(.42,.06,.03)*exp(-pow((dm-1.034)/.010,2.))*.05);}}
 float ta=aStr>0.?1.-exp(-od*aStr*.45):0.;
 vec3 c=col*cov*(1.-ta*.75)+sc;float a=max(cov,ta);
 if(cov>0.&&rt<t){c=c*(1.-rc.a)+rc.rgb;a=max(a,rc.a);}
 else if(cov<1.&&rc.a>0.){c+=rc.rgb*(1.-a);a=a+rc.a*(1.-a);}
 o=vec4(c,a);}`;
const MESH_VS = HEAD + `layout(location=0)in vec3 p;layout(location=1)in vec3 n;layout(location=2)in vec4 m0;layout(location=3)in vec4 m1;layout(location=4)in vec4 m2;layout(location=5)in vec4 prm;layout(location=6)in vec2 am;layout(location=7)in vec3 bn;uniform sampler2D BT;uniform float skin;
uniform mat4 VP;out vec3 w,N,l;out vec2 vc;flat out vec4 k;
void bone(int b,vec4 P,vec3 Q,out vec3 a,out vec3 c){int y=int(prm.w+.5);vec4 r0=texelFetch(BT,ivec2(b*3,y),0),r1=texelFetch(BT,ivec2(b*3+1,y),0),r2=texelFetch(BT,ivec2(b*3+2,y),0);a=vec3(dot(r0,P),dot(r1,P),dot(r2,P));c=vec3(dot(r0.xyz,Q),dot(r1.xyz,Q),dot(r2.xyz,Q));}
void main(){vec3 n_=n;vec4 q=vec4(p,1);if(skin>.5){vec3 a,b,c,d;bone(int(bn.x+.5),q,n,a,b);bone(int(bn.y+.5),q,n,c,d);float t=bn.z/255.;q.xyz=mix(a,c,t);n_=normalize(mix(b,d,t));}vc=vec2(am.x/255.,am.y);w=vec3(dot(m0,q),dot(m1,q),dot(m2,q));N=vec3(dot(m0.xyz,n_),dot(m1.xyz,n_),dot(m2.xyz,n_));l=p;k=prm;gl_Position=VP*vec4(w,1);}`;
const MESH = HEAD + NOISE + `in vec2 vc;in vec3 w,N,l;flat in vec4 k;out vec4 o;uniform highp sampler2DShadow SM;uniform sampler2D T0;uniform mat4 LVP;uniform float fSh,fEnv,fSSS,fBump,texel;
uniform vec3 cP,L,C,bounce,glow,glowP,sunC;uniform float R,time;uniform vec3 bP,bC;
float shadow(vec3 n){vec4 q=LVP*vec4(w+n*texel*2.2,1);vec3 s=q.xyz*.5+.5;if(any(lessThan(s,vec3(0)))||any(greaterThan(s,vec3(1))))return 1.;
 float a=h13(vec3(gl_FragCoord.xy,1.))*6.28,ca=cos(a),sa=sin(a),r=0.;mat2 m=mat2(ca,sa,-sa,ca)/2048.;
 for(int i=0;i<8;i++){float k=(float(i)+.5)/8.,t=float(i)*2.4;r+=texture(SM,vec3(s.xy+m*vec2(cos(t),sin(t))*sqrt(k)*2.6,s.z-.0006));}return r/8.;}
void main(){vec3 v=w-cP;float D=length(v);vec3 rd=v/D;
 {vec3 oc=cP-C;float b=dot(oc,rd),c=dot(oc,oc)-R*R,h=b*b-c;if(h>0.&&b<0.&&-b-sqrt(h)<D&&-b-sqrt(h)>0.)discard;}
 vec3 n=normalize(N);int mat=int(k.x+.5);float sc=k.y;vec3 q=l*sc+k.z*17.;
 float a=fbm(q*2.,4),f=vn(q*23.);float hgt=a*.7+f*.12;vec3 alb;float em=0.;float gl=.1;vec3 ec=vec3(1.,.55,.22);
 if(mat==0){alb=mix(vec3(.055,.048,.043),vec3(.24,.20,.17),a*a+f*.12);}
 else if(mat==1||mat==4){int id=int(vc.y+.5);float ao=vc.x;vec3 gz=abs(normalize(cross(dFdx(l),dFdy(l))));vec2 u=gz.x>gz.y&&gz.x>gz.z?l.zy:gz.y>gz.z?l.zx:l.xy;float fw=fwidth(u.x)+fwidth(u.y),cl=clamp(1.3-fw*70.,0.,1.);
  float tone=h13(vec3(floor(u*vec2(11.,23.)),k.z*9.)),run=fbm(vec3(l.x*30.,l.y*7.,l.z*30.)+k.z*7.,4),big=fbm(l*3.1+k.z*21.,4);
  if(id==1){alb=mix(vec3(.045,.043,.042),vec3(.10,.085,.07),f);gl=.3;hgt=f*.10;}
  else if(id==2){alb=vec3(.01);gl=0.;em=5.*k.w;ec=vec3(.30,.60,1.);}
  else if(id==3){alb=mix(vec3(.030,.026,.024),vec3(.16,.075,.040),smoothstep(.4,.7,run));gl=.25;float hot=pow(vn(l*31.+vec3(0.,0.,time*.10)),4.)*smoothstep(.16,.0,abs(l.z-.02))*smoothstep(.45,.75,vn(l*17.));em=hot*.8;ec=vec3(1.,.24,.05);hgt=f*.12;}
  else if(id==4){vec2 q=u*vec2(150.,260.);float on=step(.34,h13(vec3(floor(q),2.)));vec2 e2=abs(fract(q)-.5);alb=vec3(.02);gl=.6;em=mix(.55,on*step(max(e2.x,e2.y),.36)*1.25,cl)*step(floor((l.z+1.)*6.)/12.,k.w-.001)*1.3;ec=vec3(1.,.70,.38);}
  else{alb=mix(vec3(.235,.232,.226),vec3(.43,.425,.41),tone*.5+run*.5);alb*=mix(1.,.42,smoothstep(.52,.78,big)*.7);if(k.w<.95)alb*=mix(.10,1.,smoothstep(.02,.34,abs(l.z-.02)+(big-.5)*.18));alb=mix(alb,vec3(.20,.085,.040),smoothstep(.60,.76,run)*.55*smoothstep(.35,.65,big));alb+=vec3(.12)*smoothstep(.955,1.,ao)*smoothstep(.45,.7,run)*.6;gl=.45;
   vec2 g=abs(fract(u*vec2(26.,40.))-.5);float ln=max(smoothstep(.455,.49,g.x),smoothstep(.455,.49,g.y))*cl;alb*=1.-.40*ln;hgt=run*.10-ln*.10;
   if(gz.y<.6&&mat==1){vec2 q=l.zy*vec2(230.,170.);float bl=step(.70,h13(vec3(floor(l.zy*vec2(9.,21.)),k.z*3.+1.))),on=step(.62,h13(vec3(floor(q),k.z)));vec2 e2=abs(fract(q)-.5);float c2=clamp(1.4-fwidth(q.x)*.9,0.,1.);em=bl*mix(.07,on*step(e2.x,.30)*step(e2.y,.16),c2)*step(floor((l.z+1.)*6.)/12.,k.w-.001)*1.1;ec=vec3(1.,.74,.45);}}
  alb*=mix(.25,1.,ao);}
 else if(mat==2){alb=mix(vec3(.13,.095,.065),vec3(.50,.43,.33),smoothstep(.25,.7,a+f*.12));alb*=.6+.4*vn(q*vec3(40.,4.,40.));gl=.18;}
 else{int id=int(vc.y+.5);float fw=length(fwidth(l)),wv=clamp(1.3-fw*330.,0.,1.);float gr=fbm(l*7.+k.z*31.,5),st=fbm(l*vec3(16.,5.,16.)+k.z*9.,4),fine=vn(l*120.);
  float dirt=smoothstep(.50,.80,gr)*.42+smoothstep(.62,.84,st)*.28;dirt+=(1.-vc.x)*.40;hgt=0.;
  if(id==0||id==2){alb=id==2?vec3(.42,.05,.04):vec3(.74,.725,.69);vec2 wu=(abs(N.x)>abs(N.z)?l.zy:l.xy)*560.;hgt=(sin(wu.x)*sin(wu.y)*.03)*wv+fbm(l*9.,3)*.06;alb*=.95+.08*fine;gl=.14;}
  else if(id==1){alb=vec3(.006,.004,.002);gl=2.6;vec3 c3=l*vec3(26.)+k.z*13.;vec3 i3=floor(c3);float f1=9.,f2=9.;for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)for(int z=-1;z<=1;z++){vec3 g=vec3(x,y,z);float d=length(g+h43(i3+g).xyz-fract(c3));if(d<f1){f2=f1;f1=d;}else f2=min(f2,d);}
   float broke=step(.45,k.z)*smoothstep(.20,.03,length(l-vec3(.05*(k.z-.7)*6.,.545,.12)));alb+=broke*smoothstep(.05,.0,f2-f1)*vec3(.55);alb+=smoothstep(.50,.72,fbm(l*18.+k.z*5.,4))*vec3(.045);dirt=0.;}
  else if(id==3){alb=vec3(.42,.43,.43);vec2 pu=l.xy*vec2(7.5,6.);float pl=max(smoothstep(.47,.495,abs(fract(pu.x)-.5)),smoothstep(.47,.495,abs(fract(pu.y)-.5)));alb*=1.-.45*pl*clamp(1.2-fw*60.,0.,1.);hgt=-pl*.05+fine*.02;gl=.4;}
  else{alb=vec3(.20,.20,.205);hgt=fbm(l*60.,3)*.10;gl=.22;}
  alb=mix(alb,vec3(.075,.060,.046),clamp(dirt,0.,.88));alb=mix(alb,vec3(.020,.016,.014),smoothstep(.62,.76,fbm(l*3.0+k.z*17.,4))*step(.35,k.z)*.8);alb*=mix(.18,1.,vc.x*vc.x);}
 vec3 dx=dFdx(w),dy=dFdy(w);float hx=dFdx(hgt),hy=dFdy(hgt);vec3 gn=n;vec3 r1=cross(dy,n),r2=cross(n,dx);float det=dot(dx,r1);
 float bs=(mat==1||mat==4?.03:.09)/max(sc,.001)*k.w;if(mat==4)bs=.006;if(mat==1)bs=.03*length(N)/sc;if(mat==0||mat>=2&&mat!=4)bs=.16*length(N)/sc;
 n=normalize(abs(det)*n-sign(det)*(hx*r1+hy*r2)*bs*fBump);
 float sh=1.;{vec3 oc=w-C;float s=dot(oc,L);if(s<0.){float d=length(oc-L*s)/R;sh=smoothstep(.97,1.03,d);}if(fSh>.5)sh*=shadow(gn);}
 float nl=max(dot(n,L),0.);vec3 h=normalize(L-rd);
 vec3 c=alb*nl*sunC*sh+sunC*sh*gl*pow(max(dot(n,h),0.),24.)*.35*step(0.,nl);
 vec3 tc=normalize(C-w);float dd=length(C-w)/R;
 c+=alb*bounce*(max(dot(n,tc),0.)*.8+.2)/max(dd*dd,1.)*1.2;
 vec3 gp=glowP-w;float g2=dot(gp,gp);c+=alb*glow*max(dot(n,gp/sqrt(g2)),0.)/(.15+g2);
 {vec3 b=bP-w;float b2=dot(b,b);c+=alb*bC*(max(dot(n,b/sqrt(b2)),0.)+.06)/(.0015*R*R+b2);}
 float rim=pow(1.-max(dot(n,-rd),0.),3.);c+=sunC*sh*rim*.10*max(dot(rd,L),0.)*(alb+.05);
 if(fSSS>.5&&(mat==2||mat==3)){float th=pow(1.-max(dot(n,-rd),0.),1.6);vec3 tint=mat==2?vec3(1.,.30,.12):vec3(.10,.09,.08);
  c+=alb*tint*sunC*sh*(.22*exp(-pow((dot(gn,L)+.05)*4.,2.))+.55*pow(max(dot(rd,normalize(L+gn*.35)),0.),4.)*th);c+=alb*tint*bounce*th*.8;}
 if(fEnv>.5&&gl>.12){vec3 rf=reflect(rd,n);float fr=.05+.6*pow(1.-max(dot(n,-rd),0.),4.);vec3 e=textureLod(T0,vec2(atan(rf.z,rf.x)/6.2831853+.5,asin(clamp(rf.y,-1.,1.))/3.14159+.5),4.).rgb;e=e*e*.5;
  {vec3 oc=w-C;float b=dot(oc,rf),k=b*b-dot(oc,oc)+R*R;if(b<0.&&k>0.){vec3 hp=normalize(oc+rf*(-b-sqrt(k)));e=bounce*sunC*max(dot(hp,L),0.)*.8;}}if(mat==3&&int(vc.y+.5)==1){e=e*vec3(1.,.66,.26)*2.2+sunC*vec3(1.,.70,.32)*(pow(max(dot(rf,L),0.),900.)*40.+pow(max(dot(rf,L),0.),40.)*.10)*sh;c+=e*(.45+.55*fr);if(true){vec3 bd=normalize(bP-w);c+=bC/(.02*R*R+dot(bP-w,bP-w))*vec3(1.,.7,.35)*pow(max(dot(rf,bd),0.),60.)*.8;}}else c+=e*fr*gl*1.6;}
 if(mat==1||mat==4){float ro_=mix(.30,.62,a),a2=ro_*ro_*ro_*ro_,nh=max(dot(n,h),0.),nv=max(dot(n,-rd),.05),dn=nh*nh*(a2-1.)+1.;float D_=a2/(3.1416*dn*dn),k_=(ro_+1.)*(ro_+1.)/8.,V_=1./(4.*(nl*(1.-k_)+k_)*(nv*(1.-k_)+k_));c+=sunC*sh*nl*min(D_*V_,12.)*mix(vec3(.34,.32,.30),vec3(1.),pow(1.-max(dot(h,-rd),0.),5.))*(.35+.9*f)*.5;}
 c+=alb*.006+em*ec;
 o=vec4(c,1);}`;
const STAR_VS = HEAD + NOISE + OCC + `layout(location=0)in vec4 p;layout(location=1)in vec4 c;uniform mat4 VP;uniform vec3 cP;uniform float ps,time;out vec4 k;
void main(){gl_Position=VP*vec4(cP+p.xyz*100.,1);gl_PointSize=max(p.w*ps,1.);k=c;k.rgb*=min(p.w*ps,1.)*(1.+.12*sin(time*2.+c.a*60.))*(1.-hid(normalize(p.xyz)));}`;
const STAR = HEAD + `in vec4 k;out vec4 o;void main(){float d=length(gl_PointCoord-.5)*2.;o=vec4(k.rgb*exp(-d*d*4.),0);}`;
const FX_VS = HEAD + `layout(location=0)in vec3 p;layout(location=1)in vec4 c;layout(location=2)in vec4 k;layout(location=3)in vec3 d;uniform mat4 VP;uniform vec3 cP,C;uniform vec2 tn;uniform float R,hpx;out vec4 q;out vec2 u;flat out vec4 kk;flat out float cz;
void main(){int i=gl_VertexID;cz=(VP*vec4(p,1)).w;vec2 v=vec2(i==1||i==2||i==4?1.:-1.,i==2||i==4||i==5?1.:-1.);u=v;q=c;kk=k;vec4 a=VP*vec4(p,1);
 vec3 r=p-cP;float D=length(r);r/=D;vec3 oc=cP-C;float b=dot(oc,r),h=b*b-dot(oc,oc)+R*R;if(a.w<.01||(h>0.&&b<0.&&-b-sqrt(h)<D-.012*R)){gl_Position=vec4(2,2,2,1);return;}
 vec2 s=k.x*.5/tn;
 if(k.y>2.5){vec4 e=VP*vec4(p+d,1);if(e.w<.01){gl_Position=vec4(2,2,2,1);return;}vec2 A=a.xy/a.w,B=e.xy/e.w;float as=tn.x/tn.y;vec2 l=(B-A)*vec2(as,1.);l=length(l)>1e-5?normalize(l):vec2(1,0);vec2 nn=vec2(-l.y,l.x);float w=max(k.x*.5/tn.y/a.w,1.1/hpx);vec2 m=v.x>0.?B:A;m+=(l*v.x*w+nn*v.y*w)/vec2(as,1.);gl_Position=vec4(m*a.w,a.z,a.w);return;}
 float mn=1.4/hpx*a.w;s=max(s,vec2(mn*tn.y/tn.x,mn));gl_Position=vec4(a.xy+v*s,a.z,a.w);}`;
const FX = HEAD + NOISE + `uniform highp sampler2DArray FB;uniform sampler2D ZB;uniform float fn,side;uniform vec2 res;uniform vec3 sunC;
in vec4 q;in vec2 u;flat in vec4 kk;flat in float cz;out vec4 o;
vec4 cell(vec2 p,float f,float v,float lod){vec2 c=vec2(mod(f,fn),floor(f/fn));return textureLod(FB,vec3((c+clamp(p,.012,.988))/fn,v),lod);}
void main(){float d=length(u);
 // depth is compared here so that fire can surround a hull instead of being sliced by it
 float z=texture(ZB,gl_FragCoord.xy/res).r,zs=z>=1.?1e4:8./(400.01-(2.*z-1.)*399.99);bool puff=kk.y>.5&&kk.y<1.5;if(!puff&&kk.y<2.5&&zs<cz)discard;
 if(kk.y>2.5){if(zs<cz*.985)discard;float g=exp(-u.y*u.y*4.)*smoothstep(1.,.2,abs(u.x));o=vec4(q.rgb*g*q.a,0);return;}
 if(d>1.)discard;
 if(kk.y<.5){float g=exp(-d*d*5.)*(1.-d);o=vec4(q.rgb*g*q.a,0);return;}
 if(kk.y>1.5){float ed=smoothstep(1.,.93,d),br=vn(vec3(normalize(u+1e-4)*2.5,kk.z*9.))*.7+vn(vec3(normalize(u+1e-4)*8.,kk.z*5.))*.5;o=vec4(q.rgb*q.a*(pow(d,9.)*ed*br*.42+.02*ed),0);return;}
 // one frame of the fluid simulation, between two stored frames, sun side kept towards the sun
 float v=floor((kk.y-1.)*10.+.5),an=(kk.z-.5)*.8,ca=cos(an),sa=sin(an);vec2 p=vec2(u.x*side,u.y);p=vec2(p.x*ca-p.y*sa,p.x*sa+p.y*ca)*.985;p=vec2(p.x,-p.y)*.5+.5;
 float ff=pow(clamp(kk.w,0.,.9999),.645)*(fn*fn-1.),f0=floor(ff),lod=max(0.,log2(max(length(dFdx(p)),length(dFdy(p)))*192.));vec4 s=mix(cell(p,f0,v,lod),cell(p,f0+1.,v,lod),ff-f0);vec4 wide=cell(p,f0,v,3.2);
 vec2 np=p*vec2(1.)+kk.z*7.;float n1=vn(vec3(np*26.,kk.w*3.)),n2=vn(vec3(np*61.,kk.w*5.)),n3=vn(vec3(np*140.,kk.z));float cr=n1*.5+n2*.3+n3*.2;s.a*=smoothstep(.0,.34,s.a-(.62-cr)*.55);s.g*=.55+.9*cr;s.r*=mix(1.,smoothstep(.30,.66,cr)*1.35,smoothstep(.0,.12,kk.w)*.85+.15);float A=max(s.a,.004),E=s.r*s.r,T=clamp(E/A*1.15+.25*(1.-smoothstep(0.,.14,kk.w)),0.,1.)*mix(1.,.25,smoothstep(.20,.62,kk.w)),W=wide.r*wide.r;
 vec3 bb=mix(mix(vec3(.50,.030,.003),vec3(1.,.17,.018),smoothstep(.02,.22,T)),vec3(1.,.56,.24),smoothstep(.25,.95,T));
 float lit=s.g/A,fade=smoothstep(1.,.62,kk.w);vec3 smoke=(vec3(.105,.096,.088)*sunC*(.035+lit*lit*.55)+vec3(1.,.20,.035)*W*.12)*A;
 float r_=kk.x*.5*sqrt(max(1.-d*d,0.)),soft=smoothstep(-.75*r_,.55*r_,zs-cz);float al=s.a*smoothstep(.05,.40,s.a)*fade*q.a*soft*.8;E*=1.-smoothstep(.45,.75,kk.w);
 o=vec4((bb*E*(7.+22.*T)*mix(fade,1.,.4)+smoke*fade)*q.a*soft,al);}`;
// planar JPEG (heat, sunlight, cover stacked) into one layer
// ---- wreckage. Every fragment's path is a straight line worked out from its random numbers, so nothing
// is simulated or stored: most of it barely moves and stays heaped at the break, a little flies far.
const WRECK=`layout(location=0)in vec4 A;layout(location=1)in vec4 B;uniform vec3 O,ax,J,V;uniform vec4 hemi;uniform float S,t,seed,hw;
mat3 turn(vec3 a,float g){float c=cos(g),s=sin(g),k=1.-c;return mat3(k*a.x*a.x+c,k*a.x*a.y+s*a.z,k*a.x*a.z-s*a.y,k*a.x*a.y-s*a.z,k*a.y*a.y+c,k*a.y*a.z+s*a.x,k*a.x*a.z+s*a.y,k*a.y*a.z-s*a.x,k*a.z*a.z+c);}
vec3 path(vec4 A,vec4 B,float fast,out vec3 dir){vec3 d=turn(normalize(vec3(.3,.8,.5)),seed*6.283)*A.xyz;vec3 side=normalize(d-ax*dot(d,ax)+1e-4);vec3 p=ax*(B.x-.5)*S*.34*(.4+B.y)+side*S*hw*sqrt(B.z);float lop=mix(.45,1.9,smoothstep(-.3,.95,dot(d,J)));
 if(hemi.w>.5){d=dot(d,hemi.xyz)<0.?reflect(d,hemi.xyz):d;d=normalize(d+hemi.xyz*.35);p=d*S*.05;}
 // fingers and gaps: ejecta leaves in uneven rays
 float ray=vn(d*5.+seed*31.)*.6+vn(d*13.+seed*17.)*.4;float sp=S*(.012+fast*pow(A.w,3.2)*(.35+1.5*smoothstep(.35,.75,ray))*lop);dir=normalize(d+side*.5);return O+p+dir*sp*t+V*t;}`;
const FRAG_VS = HEAD + NOISE + WRECK + `layout(location=2)in vec3 P;layout(location=3)in vec3 N;uniform mat4 VP;uniform float fin;out vec3 w,n,l;flat out float id;
void main(){vec3 d;vec3 c=path(A,B,1.05,d);float z=S*(.0035+.034*pow(B.w,5.))*fin;vec3 a=normalize(A.yzx+B.xyz-.5);mat3 M=turn(a,B.y*40.+t*(.15+1.6*A.w)*(B.z>.5?1.:-1.));vec3 q=P*vec3(1.,.55+.9*B.x,1.);w=c+M*q*z;n=M*N;l=P;id=B.w*7.+A.w;gl_Position=VP*vec4(w,1);}`;
const FRAG = HEAD + NOISE + `in vec3 w,n,l;flat in float id;out vec4 o;uniform vec3 cP,L,C,sunC,bounce,bP,bC;uniform float R,t;
void main(){vec3 v=w-cP;float D=length(v);v/=D;vec3 oc=cP-C;float b=dot(oc,v),h=b*b-dot(oc,oc)+R*R;if(h>0.&&b<0.&&-b-sqrt(h)<D)discard;
 vec3 m=normalize(n);if(dot(m,v)>0.)m=-m;float g=vn(l*9.+id*40.),e=vn(l*31.+id*11.);vec3 alb=mix(vec3(.10,.098,.095),vec3(.40,.39,.37),smoothstep(.25,.75,fract(id*5.3)*.7+g*.4))*(.75+.4*e);alb=mix(alb,vec3(.045,.038,.034),smoothstep(.55,.8,g)*.8);
 vec3 oC=w-C;float s=dot(oC,L),sh=s<0.?smoothstep(.97,1.03,length(oC-L*s)/R):1.;float nl=max(dot(m,L),0.);vec3 hv=normalize(L-v);
 vec3 c=alb*nl*sunC*sh+sunC*sh*pow(max(dot(m,hv),0.),40.)*step(.55,fract(id*9.1))*.9*step(0.,nl);
 vec3 tc=normalize(C-w);c+=alb*bounce*(max(dot(m,tc),0.)*.9+.1)*.7;vec3 q=bP-w;float q2=dot(q,q);c+=alb*bC*(max(dot(m,q/sqrt(q2)),0.)+.05)/(.0012*R*R+q2);
 float hot=step(.93,fract(id*3.7))*exp(-t*.55)*smoothstep(.45,.8,e);c+=vec3(1.,.20,.03)*hot*1.6;o=vec4(c+alb*.004,1);}`;
const GRIT_VS = HEAD + NOISE + WRECK + `uniform mat4 VP;uniform vec3 cP,C,L,sunC;uniform float R,ps,fin;uniform int kind;out vec4 k;flat out float zz,soft;
vec3 bb(float T){return T<.33?mix(vec3(.35,.02,.002),vec3(1.,.16,.015),T*3.):T<.66?mix(vec3(1.,.16,.015),vec3(1.,.48,.14),(T-.33)*3.):mix(vec3(1.,.48,.14),vec3(1.,.82,.58),(T-.66)*3.);}
void main(){vec3 d;vec3 w=path(A,B,kind==1?1.9:kind==2?1.5:1.25,d);gl_Position=VP*vec4(w,1);zz=gl_Position.w;soft=0.;float sz=1.;k=vec4(0);
 vec3 v=w-cP;float D=length(v);v/=D;vec3 oc=cP-C;float b=dot(oc,v),h=b*b-dot(oc,oc)+R*R;if(gl_Position.w<.01||(h>0.&&b<0.&&-b-sqrt(h)<D)){gl_Position=vec4(2,2,2,1);gl_PointSize=1.;return;}
 vec3 oC=w-C;float s=dot(oC,L),sh=s<0.?smoothstep(.97,1.03,length(oC-L*s)/R):1.;
 if(kind==0){// grit: dull grey, now and then a face turns and flashes in the sun
  float glint=pow(max(sin(t*(1.+7.*B.y)+B.w*50.),0.),14.);sz=S*.0016*(.5+1.6*B.w*B.w)*ps/zz;k=vec4(sunC*sh*(.10+.16*B.y+1.5*glint*step(.6,B.x)),.9);}
 else if(kind==1){// hot flecks cooling through red
  float T=(1.05-.25*B.y)*exp(-t*(.35+1.5*B.z));sz=S*.0013*(.6+B.w)*ps/zz;k=vec4(bb(clamp(T,0.,1.))*smoothstep(.10,.5,T)*(4.+16.*T*T),0.);}
 else{// haze: finest dust, lit from behind or the side
  float fw=.35+1.3*pow(max(dot(v,L),0.),3.);sz=S*(.045+.075*B.w)*(1.+t*.45)*ps/zz;k=vec4(vec3(.50,.48,.46)*sunC*sh*fw*.55,1.)*((.11/(1.+4.*t*t)+.006*exp(-t*.16))*smoothstep(0.,.10,t)*(1.-smoothstep(.10,.55,A.w*A.w)));soft=1.;}
 k*=fin;if(sz<1.){k*=soft>.5?1.:max(sz*sz,.10);sz=1.;}gl_PointSize=min(sz,180.);}`;
const GRIT = HEAD + `in vec4 k;flat in float zz,soft;out vec4 o;uniform sampler2D ZB;uniform vec2 res;void main(){float z=texture(ZB,gl_FragCoord.xy/res).r,zs=z>=1.?1e4:8./(400.01-(2.*z-1.)*399.99);if(zs<zz)discard;vec2 u=gl_PointCoord*2.-1.;float d=dot(u,u);if(d>1.)discard;o=k*(soft>.5?(1.-d)*(1.-d):1.);}`;
const PACK = HEAD + `in vec2 uv;out vec4 o;uniform sampler2D T0;void main(){vec2 p=vec2(uv.x,uv.y/3.);o=vec4(texture(T0,p).r,texture(T0,p+vec2(0.,1./3.)).r,0.,smoothstep(.012,1.,texture(T0,p+vec2(0.,2./3.)).r));}`;
const DOWN = HEAD + `in vec2 uv;out vec4 o;uniform sampler2D T0;uniform vec2 px;uniform float first;
vec3 s(vec2 d){vec3 c=min(texture(T0,uv+d*px).rgb,vec3(60.));if(first>.5){float l=max(c.r,max(c.g,c.b));c*=max(l-.85,0.)/max(l,1e-3);c/=1.+l*.06;}return c;}
void main(){o=vec4(s(vec2(0))*.25+(s(vec2(-1,-1))+s(vec2(1,-1))+s(vec2(-1,1))+s(vec2(1,1)))*.125+(s(vec2(-2,0))+s(vec2(2,0))+s(vec2(0,2))+s(vec2(0,-2)))*.0625,1);}`;
const UP = HEAD + `in vec2 uv;out vec4 o;uniform sampler2D T0;uniform vec2 px;uniform float gain;
void main(){vec3 c=texture(T0,uv).rgb*.25;for(int i=0;i<4;i++){float a=float(i)*1.5708;vec2 d=vec2(cos(a),sin(a));c+=texture(T0,uv+d*px*1.4).rgb*.125;c+=texture(T0,uv+(d+vec2(-d.y,d.x))*px).rgb*.0625;}o=vec4(c*gain,1);}`;
// horizontal smear of the brightest bloom level: the anamorphic lens streak
// slow average of scene brightness: the iris
const LUM = HEAD + `in vec2 uv;out vec4 o;uniform sampler2D T0,T1;uniform float rate,hold;void main(){float s=0.;for(int i=0;i<6;i++)for(int j=0;j<4;j++){vec3 c=texture(T0,(vec2(i,j)+.5)/vec2(6.,4.)).rgb;s+=log(max(dot(c,vec3(.2126,.7152,.0722)),.002));}s=exp(s/24.);if(hold>0.)s=max(s,texture(T1,vec2(.5)).r*hold);o=vec4(vec3(s),rate);}`;
const STREAK = HEAD + `in vec2 uv;out vec4 o;uniform sampler2D T0;uniform float dx,cut;
void main(){vec3 c=vec3(0);float w=0.;for(int i=-6;i<=6;i++){float k=exp(-abs(float(i))*.22);vec3 s=texture(T0,uv+vec2(float(i)*dx,0)).rgb;if(cut>0.){float l=max(s.r,max(s.g,s.b));s*=max(l-cut,0.)/max(l,1e-3);}c+=s*k;w+=k;}o=vec4(c/w,1);}`;
const POST = HEAD + NOISE + `in vec2 uv;out vec4 o;uniform sampler2D T0,T1,T2;uniform sampler2D T3,T4;uniform float adapt,surge,keep;uniform vec4 vd;uniform vec3 lift,gain;uniform float split,flare,con,time,expo,bloom,ca,vig,grain,sat,fade,asp;
vec3 aces(vec3 v){v=mat3(.59719,.07600,.02840,.35458,.90834,.13383,.04823,.01566,.83777)*v*1.45;v=(v*(v+.0245786)-.000090537)/(v*(.983729*v+.4329510)+.238081);return clamp(mat3(1.60475,-.10208,-.00327,-.53108,1.10813,-.07276,-.07367,-.00605,1.07602)*v,0.,1.);}
void main(){vec2 d=uv-.5;float r2=dot(d,d);vec2 k=d*r2*ca;
 vec3 c=vec3(texture(T0,uv-k).r,texture(T0,uv).g,texture(T0,uv+k).b);vec3 bm=texture(T1,uv).rgb;float dirt=smoothstep(.52,.80,fbm(vec3(uv*vec2(asp,1.)*4.3,2.),4))*.8+smoothstep(.66,.74,vn(vec3(uv*vec2(asp,1.)*17.,5.)))*.5;c+=bm*bloom*vec3(1.08,.95,.90)*(1.+.2*dirt);
 c+=texture(T2,uv).rgb*vec3(.75,.85,1.)*flare;
 if(vd.w>0.){vec2 e=(uv-vd.xy)*vec2(asp,1.);float L=max(length(e),1e-4);vec2 q=e/L;float n=fbm(vec3(q*1.5,time*.55),4)*.75+fbm(vec3(q*5.,time*.9+3.),3)*.25;float r=L/(vd.z*(.55+.85*n));float in_=smoothstep(1.03,.90,r);
  float fold=ridge(vec3(q*(2.2+L*3.),L*7.-time*1.1),4);c*=1.-.99*in_*vd.w;c+=vd.w*(vec3(.75,.88,1.)*exp(-pow((r-1.03)*13.,2.))*.35*n+in_*vec3(.30,.055,.04)*pow(fold,5.)*.55*smoothstep(.1,.8,r));}
 {float sl=max(texture(T3,vec2(.5)).r,.004),nw=texture(T4,vec2(.5)).r,rs=max(nw/sl,1e-3);c*=expo*mix(1.,clamp(.075/sl,.50,1.35),adapt)*mix(1.,rs>1.25?pow(1.25/rs,.85):rs<.7?min(pow(.7/rs,.5),1.5):1.,surge);} // the iris clamps sudden surges: a flash limiter
 float l=dot(c,vec3(.2126,.7152,.0722));c=max(mix(vec3(l),c,sat),0.);c=c*gain+lift*.012;{float y=dot(c,vec3(.2126,.7152,.0722));float s=smoothstep(0.,.55,y);c=mix(c,c*mix(vec3(.42,.98,1.22),vec3(1.17,.96,.80),s),split);}
 c*=1.-vig*smoothstep(.08,.62,dot(d*vec2(asp/1.6,1.),d*vec2(asp/1.6,1.))*1.6);
 c=pow(aces(c),vec3(1./2.2));c=mix(c,c*c*(3.-2.*c),con);
 {vec2 gp=gl_FragCoord.xy/1.5;float g=vn(vec3(gp,floor(time*24.)*7.3))+vn(vec3(gp*.61+31.,floor(time*24.)*3.1))-1.,y=dot(c,vec3(.33));c+=g*grain*(.35+2.6*y*(1.-y));}
 o=vec4(c*fade,keep);}`;
const DEPTH = HEAD + 'void main(){}';
// Lens pass: shockwave refraction, volumetric dust, depth of field, camera motion blur
const LENS = HEAD + NOISE + `in vec2 uv;out vec4 o;uniform sampler2D T0,T1,T2;` + RAY + `
uniform vec3 pR,pU,pF,pP,C,L,sunC,bounce;uniform vec2 ptn,res;uniform float R,foc,focus,fDof,fMb,fVol,fAO,time;uniform vec4 shk;
float vz(vec2 q){float z=texture(T1,q).r;return z>=1.?1e3:8./(400.01-(2.*z-1.)*399.99);}
float coc(vec2 q){return clamp((focus/vz(q)-foc)*.16,0.,1.);}
void main(){vec2 q=uv;if(shk.w>0.){vec2 as=vec2(res.x/res.y,1.),dv=(uv-shk.xy)*as;float l=length(dv),e=(l-shk.z)/(.035+shk.z*.10);q=clamp(uv-dv/max(l,1e-4)/as*shk.w*exp(-e*e)*sign(shk.z),.001,.999);}
 vec2 n=q*2.-1.;vec3 rd=cF+cR*n.x*tn.x+cU*n.y*tn.y;float rl=length(rd);rd/=rl;float D=vz(q)*rl;
 vec3 oc=cP-C;float b=dot(oc,rd),h=b*b-dot(oc,oc)+R*R;if(h>0.&&b<0.){float t=-b-sqrt(h);if(t>0.)D=min(D,t);}
 vec3 c=texture(T0,q).rgb;
 if(fAO>0.){float z=vz(q);if(z<900.){float wr=.020*R,pr=clamp(wr/z/tn.y*.5,2./res.y,.06),oc_=0.,j=h13(vec3(gl_FragCoord.xy,9.))*6.28;for(int i=0;i<12;i++){float k=sqrt((float(i)+.5)/12.),an=float(i)*2.4+j;vec2 s=q+vec2(cos(an)*res.y/res.x,sin(an))*pr*k;float dz=z-vz(s);oc_+=smoothstep(.06*wr,.35*wr,dz)*smoothstep(3.*wr,wr,dz);}c*=1.-.78*fAO*min(oc_/7.,1.);}}
 if(fMb>0.){vec3 w=cP+rd*min(D,11.)-pP; // sky pulled close so it streaks past
 float z=dot(w,pF);vec2 p=vec2(dot(w,pR)/ptn.x,dot(w,pU)/ptn.y)/max(z,.01)*.5+.5;vec2 v=(q-p)*fMb;float l=length(v);v*=min(1.,.24/max(l,1e-5));
  if(z>0.&&l>.0008){float j=h13(vec3(gl_FragCoord.xy,3.))-.5;c=vec3(0);for(int i=0;i<16;i++)c+=texture(T0,clamp(q+v*((float(i)+.5+j)/16.-.5),.001,.999)).rgb;c*=.0625;}}
 else if(fDof>0.){float w=1.,mr=res.y/720.*13.*fDof;for(int i=0;i<22;i++){float k=sqrt((float(i)+.5)/22.)*mr,a=float(i)*2.39996+6.28*h13(vec3(gl_FragCoord.xy,5.));vec2 t=q+vec2(cos(a),sin(a))*k/res;float s=clamp(coc(t)*mr-k+1.,0.,1.);c+=texture(T0,t).rgb*s;w+=s;}c/=w;}
 if(fVol>0.){float m=min(D,R*5.5),j=h13(vec3(gl_FragCoord.xy,fract(time)*61.)),s=0.;float od=0.;for(int i=0;i<8;i++){vec3 p=cP+rd*m*(float(i)+j)/8.-C;float g=dot(p,L);float sh=g<0.?smoothstep(.94,1.06,length(p-L*g)/R):1.;vec3 u=p/R+vec3(time*.004,0,0);float d=vn(u*1.4);d*=d*(.4+vn(u*4.3));od+=d;s+=d*sh;}
  float ph=.35+1.3*pow(max(dot(rd,L),0.),4.);c=c*exp(-od*m/R*.004*fVol)+(sunC*vec3(1.,.74,.55)*ph*s*.0052+bounce*od*.0009)*m/R*fVol;}
 o=vec4(c,1);}`;
return {DEPTH,LENS,BAKE,VS_FS,SKY,PLANET,MESH_VS,MESH,STAR_VS,STAR,FX_VS,FX,FRAG_VS,FRAG,GRIT_VS,GRIT,PACK,LUM,DOWN,UP,STREAK,POST};
})();
