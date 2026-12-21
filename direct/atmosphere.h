#pragma once
// Both eyes use the same positions, breath sample and clock for each XR frame.
constexpr const char *COLOR_SOURCE = R"GLSL(
uniform int srgb,night;
vec3 displayColor(vec3 rgb) {
    rgb=clamp(rgb,0.,1.);
    if(night==1)rgb=vec3(dot(rgb,vec3(.31,.53,.16)),0.,0.);
    if(night==2)rgb*=vec3(1.,.75,.48);
    if(srgb!=0)rgb=mix(rgb/12.92,pow((rgb+.055)/1.055,vec3(2.4)),step(vec3(.04045),rgb));
    return rgb;
}
)GLSL";
constexpr const char *AIR_VS = R"GLSL(#version 300 es
precision highp float;
precision highp int;
uniform vec4 eyeQuat,bounds;
uniform vec3 eyePos,worlds;
uniform float seconds,opening,flow,pulse;
uniform vec4 breath;
uniform float drift;
vec4 project(vec3 position){
    vec3 u=position-eyePos;
    vec3 p=u+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,u)+eyeQuat.w*u);
    float z=-p.z;
    vec2 l=bounds.xz,r=bounds.yw;
    return vec4((2.*p.xy-z*(r+l))/(r-l),z-.10,z);
}
vec2 corner(int i) {
    return vec2((i==1||i==2||i==4)?1.:0.,(i==2||i==4||i==5)?1.:0.);
}
float seed(float id){return fract(sin(id*93.817+13.089)*13179.627);}
out vec3 detail;
out vec4 tint;
void main(){
    int quad=gl_VertexID/6;
    vec2 uv=corner(gl_VertexID%6);
    vec3 p;
    if(quad<960){
        // Three translucent folds of polar light. Curve the hem independently
        // of the top edge, so a breath lifts a ribbon rather than the sky.
        float j=float(quad/320),a=(float(quad%320)+uv.x)*(6.2831853/320.)-3.14159265;
        float u=a+.042*drift+j*1.93;
        float arc=sin(4.*u+.75*sin(2.*a)+drift*.031);
        float sail=.5+.5*cos(3.*a-.08*drift+.77*j);
        float r=22.-j*4.+2.45*arc+sin(7.*u+.56*arc);
        float lift=.026+.16*opening+.021*flow+.083*breath.z;
        float base=.05+.053*j+.075*arc+.025*sin(8.*u)+lift*(.34+.66*sail);
        base+=.014*breath.y*sin(a*17.+drift*.85+j)+.024*breath.x*sail;
        float v=uv.y;
        float height=r*(base+(.36+.24*sail+.08*opening)*v);
        float angle=a+.036*arc+v*(.14*sin(3.*a+.7*j)+.07*opening);
        p=vec3(r*sin(angle),height,-r*cos(angle));
        float w=worlds.x+.24*worlds.y;
        float density=.092+.31*sail+.095*opening+.13*breath.x+.27*breath.z;
        float gap=smoothstep(.04,.54,abs(a+.12));
        tint=vec4(mix(vec3(.09,.92,.79),vec3(.54,.31,1.),.3+.28*arc+.2*j),w*density*gap);
        tint.rgb=mix(tint.rgb,vec3(1.,.79,.52),breath.w*.43);
        detail=vec3(a*52.+6.*arc+drift*.42+j*1.6,v,0.);
    }else if(quad<1680){
        // Volumetric flecks of plankton, opal dust and falling sun motes.
        float id=float(quad-960),s=seed(id),z=seed(id+311.),m=seed(id+133.);
        float ang=id*2.399963+sin(.21*drift+id)*.094;
        float r=8.6+z*18.6;
        float shore=worlds.z+.4*worlds.y;
        float rise=opening*(.32+.67*s)+.14*flow+breath.z*(.32+.6*s);
        float ht=-.79+pow(m,2.)*(12.5+5.*shore)+.48*sin(id+.32*drift)+rise;
        vec3 pos=vec3(sin(ang)*r,ht,-cos(ang)*r);
        vec3 across=vec3(cos(ang),0.,sin(ang));
        vec2 billboard=uv*2.-1.;
        float size=(.025+.075*s*s)*(1.+.36*breath.x+.58*breath.z+.45*breath.w);
        // Stretch the flecks along their own tangents as the cadence rises.
        vec2 axis=vec2(cos(.21*drift+id),.4*cos(.32*drift+id));
        billboard+=axis*(1.9*breath.y*dot(billboard,axis));
        p=pos+size*(across*billboard.x+vec3(0.,1.,0.)*billboard.y);
        vec3 hue=worlds.x*vec3(.35,.91,1.)+worlds.y*vec3(1.,.69,.55)+worlds.z*vec3(1.,.77,.33);
        float life=.6+.32*sin(drift*.28+id);
        hue=mix(hue,vec3(1.,.85,.56),.81*breath.w);
        tint=vec4(hue,min(1.,life*(.47+.46*s)+.19*breath.x+.22*breath.w)*dot(worlds,vec3(1.))*smoothstep(-.76,-.11,ht));
        detail=vec3(uv*2.-1.,1.);
    }else{
        // Distant birds. Stagger the wing beats and bank as the flock turns.
        int q=quad-1680;
        float bird=float(q/16),side=(q%16<8)?-1.:1.;
        float s=(float(q%8)+uv.x)/8.;
        float a=.012*seconds+.052*bird-.84+.03*sin(.173*seconds+bird);
        float r=34.+17.*seed(bird);
        float bank=.27*sin(.34*seconds+bird);
        float flap=.38*sin(2.83*seconds+bird*2.03)*(.25+.75*smoothstep(-.2,.81,cos(bird+seconds*.6)));
        float span=1.05+.28*seed(bird+1.);
        vec3 across=vec3(cos(a),0.,sin(a));
        vec3 centre=vec3(sin(a)*r,r*(.116+.09*seed(bird+3.)+.03*opening+.019*sin(bird*.73+seconds*.19)),-cos(a)*r);
        float chord=.115*(1.-s*s)+.007;
        float curve=sin(s*3.14159265)*.15+s*(.08+bank*side+flap);
        p=centre+span*(side*s*across+vec3(0.,curve+chord*(uv.y-.5),0.));
        tint=vec4(.114,.077,.136,worlds.z*(.68-.19*seed(bird)));
        detail=vec3(uv,2.);
    }
    gl_Position=project(p);
}
)GLSL";
constexpr const char *AIR_FS = R"GLSL(#version 300 es
precision highp float;
in vec3 detail;
in vec4 tint;
out vec4 C;
// DISPLAY_COLOR
void main(){
    vec3 c=tint.rgb;
    float alpha=tint.a;
    if(detail.z<.5){
        float u=detail.x,v=detail.y;
        float fold=.6+.18*sin(u)+.12*sin(2.72*u+.7*sin(u))+.10*sin(6.11*u);
        float silk=smoothstep(0.,.065,v)*exp(-v*4.8);
        float hem=.25*exp(-abs(v-.043)*54.);
        alpha*=fold*(silk+hem)*(1.-smoothstep(.72,1.,v));
        c+=vec3(.10,.18,.18)*exp(-abs(v-.035)*18.);
    }else if(detail.z<1.5){
        float d=dot(detail.xy,detail.xy);
        alpha*=.74*exp2(-d*20.)+.25*exp2(-d*4.6);
        c+=.35*exp2(-d*20.);
    }
    C=vec4(displayColor(c)*alpha,alpha);
}
)GLSL";
// Visual-only, world-locked cinema. The entire frame (including water)
// has the same angular scale horizontally and vertically. A soft surround
// leaves the real-time world visible around the edges.
constexpr const char *SERENE_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 uv;
out vec4 C;
uniform vec4 eyeQuat,bounds;
uniform highp sampler2D filmTex;
uniform float filmMix;
uniform vec4 breath;
void main(){
    vec3 v=normalize(vec3(mix(bounds.xz,bounds.yw,uv),-1.));
    vec3 ray=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    vec2 dims=vec2(textureSize(filmTex,0));
    vec2 angle=vec2(atan(ray.x,-ray.z),asin(clamp(ray.y,-1.,1.))-.064);
    vec2 at=.5+angle*(dims.x/1.53)/dims;
    vec2 edge=min(at,1.-at);
    float mask=smoothstep(.0,.065,edge.x)*smoothstep(.0,.11,edge.y);
    float fade=smoothstep(.0,1.,filmMix);
    vec3 film=vec3(0.);
    if(mask>0.){
        vec2 d=1./dims;
        film=textureLod(filmTex,at,0.).rgb;
        // Bounded local contrast after bilinear filtering. Retain the
        // original luminance on flat tones and avoid bright compression halos.
        vec3 avg=.25*(textureLod(filmTex,at+vec2(d.x,0.),0.).rgb+
                      textureLod(filmTex,at-vec2(d.x,0.),0.).rgb+
                      textureLod(filmTex,at+vec2(0.,d.y),0.).rgb+
                      textureLod(filmTex,at-vec2(0.,d.y),0.).rgb);
        film+=clamp(.24*(film-avg),vec3(-.024),vec3(.024));
    }
    float dim=.58*(1.-mask);
    // Let the breath catch the surround. Keep the decoded picture unchanged.
    float halo=exp(-length(max(abs(angle)-vec2(.765,.328),vec2(0.)))*9.);
    vec3 surround=vec3(.015,.031,.063)+halo*(vec3(.026,.12,.17)*(breath.x+.7*breath.z)
                    +vec3(.285,.166,.064)*breath.w);
    C=vec4((displayColor(film)*mask+displayColor(surround)*dim)*fade,
           (mask+dim)*fade);
}
)GLSL";
// HUD and hand pointer are always composited last.
constexpr const char *READOUT_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 uv;
out vec4 C;
uniform vec4 eyeQuat,bounds;
uniform vec3 eyePos;
uniform sampler2D hudTex;
uniform vec3 cursor;
uniform float fill,flow,pulse,seconds,still;
uniform int drawGauge;
// DISPLAY_COLOR
void main(){
    vec3 v=vec3(mix(bounds.xz,bounds.yw,uv),-1.);
    vec3 ray=v+2.*cross(eyeQuat.xyz,cross(eyeQuat.xyz,v)+eyeQuat.w*v);
    if(ray.z>=-.01)discard;
    vec2 p=eyePos.xy+ray.xy*((-6.-eyePos.z)/ray.z);
    vec2 at=vec2(.5+p.x/5.5,.5-p.y/(5.5*896./1536.));
    if(any(lessThan(at,vec2(0)))||any(greaterThan(at,vec2(1))))discard;
    vec4 h=texture(hudTex,at);
    vec3 c=h.rgb;
    float a=h.a;
    if(drawGauge!=0){
        vec2 q=(p-vec2(0.,-.112))/.305;
        float dist=length(q);
        if(dist<1.27){
            float ring=exp(-abs(dist-1.)*48.);
            float meniscus=2.*fill-.99+.026*sin(7.*q.x+seconds*1.6);
            float liquid=(1.-smoothstep(-.02,.02,q.y-meniscus))*(1.-smoothstep(.95,.995,dist));
            float light=exp(-abs(q.y-meniscus)*38.)*(1.-smoothstep(.96,.995,dist));
            vec3 tint=mix(vec3(.33,.90,1.),vec3(1.,.694,.33),smoothstep(.0,.68,-flow));
            float ca=(1.-a)*(1.-still*.65);
            float k=ca*(.72*(1.-smoothstep(.967,1.,dist))+.22*ring);
            c+=k*(vec3(.015,.051,.096)+tint*(.106+.42*liquid+.6*light+.35*ring));
            a+=k;
            float rim=exp(-abs(dist-1.11)*49.)*(.22+.69*pulse);
            c+=rim*ca*tint;a=max(a,rim*ca);
        }
    }
    vec4 beforeCursor=vec4(c,a);
    float d=length(p-cursor.xy);
    float pointer=1.-smoothstep(.064,.078,d);
    c=mix(c,vec3(.015,.04,.05),pointer);
    c=mix(c,vec3(1.,.84,.48),1.-smoothstep(.007,.015,abs(d-.048)));
    c+=vec3(1.)*(1.-smoothstep(.009,.019,d));
    a=max(a,pointer);
    c=mix(beforeCursor.rgb,c,cursor.z);
    a=mix(beforeCursor.a,a,cursor.z);
    if(a<.002)discard;
    C=vec4(displayColor(c/a)*a,a);
}
)GLSL";
