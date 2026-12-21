#pragma once
extern "C" const unsigned char sf156geo[],sf156map[],sf156contact[];
constexpr const char* LEDGE_VS=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 st;
layout(location=3) in vec4 axis;
layout(location=4) in float kind;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
out vec3 world,norm;
out vec4 tangent;
out vec2 uvRock;
flat out float layer;
void main(){
    vec3 rel=point-eyePos-vec3(0.,.77,2.24);
    vec3 q=rel+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,rel)+eyeQuat.w*rel);
    float z=-q.z;
    vec2 clip=(2.*q.xy-z*(bounds.yw+bounds.xz))/(bounds.yw-bounds.xz);
    gl_Position=vec4(clip,z-.036,z);
    world=point;norm=normal;tangent=axis;uvRock=st;layer=kind;
})GLSL";
constexpr const char* LEDGE_FS=R"GLSL(#version 300 es
precision highp float;
precision highp int;
in vec3 world,norm;
in vec4 tangent;
in vec2 uvRock;
flat in float layer;
uniform highp sampler2DArray rockMaps;
uniform vec3 eyePos;
uniform vec4 fire,flamePoint;
uniform float quench,seconds,emberTide;
uniform vec4 wash,squall;
out vec4 C;
void main(){
    vec3 V=eyePos+vec3(0.,.77,2.24)-world;
    float dist=length(V);
    V/=max(.005,dist);
    // Only show the scanned rock above the dry beach. A submerged
    // triangle several metres down can project *through* the shallows
    // when the eye is above the sand. Clip at the ray's sand crossing.
    if(world.y<0. && V.y>.00001){
        vec2 sand=world.xz-world.y/V.y*V.xz;
        vec2 shore=vec2(.79*sand.x-.145*sand.y,min(.0,sand.y-.39));
        float shelf=length(shore)-2.91+.204*sin(1.71*sand.x+.73*sand.y)+
                                          .118*sin(2.61*sand.y-3.13*sand.x);
        if(shelf<.46) discard;
    }
    vec4 stone=texture(rockMaps,vec3(uvRock,layer),-.32);
    vec4 fine=texture(rockMaps,vec3(uvRock,layer+1.),-.24);
    vec3 N=normalize(norm);
    vec3 T=normalize(tangent.xyz-N*dot(N,tangent.xyz));
    vec3 B=cross(N,T)*tangent.w;
    vec3 m=fine.xyz*2.-1.;
    // Keep the scanned relief legible at night. The source normal is already
    // mip-filtered, so a modest gain exposes its large facets without adding
    // a noisy procedural bump or another texture fetch.
    N=normalize(N*max(.32,m.z)+.94*(m.x*T+m.y*B));
    float ao=.21+.79*stone.a;
    vec3 albedo=mix(stone.rgb,vec3(dot(stone.rgb,vec3(.29,.57,.14))),.34);
    vec3 moon=normalize(vec3(.39,.52,-.72));
    float horizon=.32+.68*max(0.,N.y);
    float back=max(0.,dot(N,moon));
    float wet=1.-smoothstep(-.035,.13+.14*wash.y+.07*wash.w+.04*stone.r,world.y);
    vec3 dry=vec3(.270,.312,.378)*(.25+.68*horizon+.96*back);
    vec3 color=albedo*dry*ao;
    vec3 R=reflect(-V,N);
    float glint=max(0.,dot(R,moon));
    float fres=1.-max(0.,dot(N,V));
    fres=fres*fres*fres*fres;
    float softness=1.-fine.a;
    vec3 cold=vec3(.188,.238,.348);
    color=mix(color,color*.62+(.12+.37*max(0.,R.y))*cold*(.31+.69*fres)*ao,wet);
    color+=cold*ao*((.025+.26*wet+.08*softness)*pow(glint,13.)+
                 (.09+.35*wet)*pow(glint,78.));
    float pulse=squall.z*max(0.,dot(N,vec3(squall.x,.30,-squall.y)));
    color+=cold*(.064+.34*pulse)*ao*horizon;
    color+=cold*(.035+.084*wet)*ao*pow(fres,.58)*max(.0,N.y+.3);
    color+=cold*.12*back*ao*(.23+wet*pow(glint,4.));
    color*=.67+.33*smoothstep(-.075,.07,world.y);
    if(emberTide>0.){
        float lap=exp2(-7.3*max(.0,world.y))*(.28+.72*wash.y);
        float facingWater=.29+.42*horizon+.51*wet+.25*fres;
        color*=mix(vec3(1.),vec3(.64,1.01,1.11),emberTide);
        color+=vec3(.0,.123,.119)*emberTide*ao*lap*facingWater;
    }
    vec3 light=flamePoint.xyz-world;
    float d2=dot(light,light); light*=inversesqrt(d2+.0001);
    float flame=clamp(.068+.66*flamePoint.w,0.,1.4);
    float orange=(.12+max(.0,dot(N,light)))*ao;
    color+=vec3(1.,.51,.218)*flame*(1.-.81*quench)*(1.-smoothstep(2.8,5.7,sqrt(d2)))*
         (albedo*orange*2.71+(.19+wet)*pow(max(0.,dot(R,light)),23.)*.83)/(.73+d2);
    // Salt haze pools at the waterline. The higher, exposed facets
    // catch the same blue light as the swell and remain more distinct.
    float shelf=smoothstep(8.,32.,dist);
    float mist=exp2(-.56*max(0.,world.y));
    float exposure=shelf*(1.-mist)*ao;
    color+=vec3(.068,.086,.117)*exposure*(.13+.84*back+.29*horizon);
    float air=1.-exp2(-.0126*max(0.,dist-3.));
    vec3 haze=vec3(.087,.109,.149)*(.81+.36*squall.z+.34*mist);
    haze*=mix(vec3(1.),vec3(.67,1.08,1.10),emberTide);
    color=mix(color,haze,air*(.74+.26*mist));
    C=vec4(color,1.);
})GLSL";
struct Ledge156{
    WorldLayer pass;
    GLuint maps=0,contact=0,verts=0,faces=0,grid=0;
    GLsizei count=0; GLint foam=-1,weather=-1,flameLoc=-1;
    void create(){
        pass.create(LEDGE_VS,LEDGE_FS);if(!pass.id)return;
        glUseProgram(pass.id);
        glUniform1i(glGetUniformLocation(pass.id,"rockMaps"),0);
        flameLoc=glGetUniformLocation(pass.id,"flamePoint");foam=glGetUniformLocation(pass.id,"wash");weather=glGetUniformLocation(pass.id,"squall");
        GLuint nv=0;std::memcpy(&nv,sf156geo,4);std::memcpy(&count,sf156geo+4,4);
        glGenVertexArrays(1,&grid);glBindVertexArray(grid);
        glGenBuffers(1,&verts);glBindBuffer(GL_ARRAY_BUFFER,verts);
        glBufferData(GL_ARRAY_BUFFER,nv*52,sf156geo+8,GL_STATIC_DRAW);
        for(int i=0,off=0;i<5;i++){
            int size=i<2?3:i==2?2:i==3?4:1;
            glVertexAttribPointer(i,size,GL_FLOAT,GL_FALSE,52,(void*)uintptr_t(off*4));
            glEnableVertexAttribArray(i);off+=size;
        }
        glGenBuffers(1,&faces);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,faces);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,count*2,sf156geo+8+nv*52,GL_STATIC_DRAW);
        glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,0);
        glActiveTexture(GL_TEXTURE0);glGenTextures(1,&maps);
        glBindTexture(GL_TEXTURE_2D_ARRAY,maps);
        constexpr GLenum astc4x4=0x93B0;
        glTexStorage3D(GL_TEXTURE_2D_ARRAY,11,astc4x4,1536,1536,8);
        const unsigned char *packed=sf156map;
        for(int level=0,w=1536,h=1536;level<11;++level,w=std::max(1,w/2),h=std::max(1,h/2)){
            const int bw=(w+3)/4,bh=(h+3)/4,bytes=bw*bh*16;
            glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY,level,0,0,0,w,h,8,astc4x4,bytes*8,packed);
            packed+=bytes*8;
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAX_LEVEL,10);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glActiveTexture(GL_TEXTURE4);glGenTextures(1,&contact);
        glBindTexture(GL_TEXTURE_2D,contact);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,1024,1024);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1024,1024,GL_RGBA,GL_UNSIGNED_BYTE,sf156contact);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glActiveTexture(GL_TEXTURE0);
        if(glGetError()!=GL_NO_ERROR)count=0;
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,const ShoreBreak&front,const OffshoreCell&cell,const HearthLight&light){
        if(!count)return;
        glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D,contact);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,maps);
        pass.set(s,e,f);
        glUniform4f(flameLoc,light.centre[0],light.centre[1],light.centre[2],light.flux);
        glUniform4fv(foam,1,front.wash);glUniform4fv(weather,1,cell.state);
        glBindVertexArray(grid);glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_SHORT,nullptr);
        glBindVertexArray(vao);
    }
    void clear(){
        pass.clear();glDeleteTextures(1,&maps);glDeleteTextures(1,&contact);
        glDeleteBuffers(1,&verts);glDeleteBuffers(1,&faces);glDeleteVertexArrays(1,&grid);
        maps=contact=verts=faces=grid=0;count=0;foam=weather=flameLoc=-1;
    }
};
