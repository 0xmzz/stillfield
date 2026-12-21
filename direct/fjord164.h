#pragma once
// These banks share the existing rock / sea / rain depth buffer. The
// distant bank is drawn first. The nearer two occlude it in each eye.
constexpr const char* FJORD_VS=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec3 p;
layout(location=1) in vec3 geology;
layout(location=2) in vec2 ridge;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
out vec3 rock;
out vec2 rangeTop;
void main(){
    vec3 rel=p-eyePos-vec3(0.,.77,2.24);
    vec3 q=rel+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,rel)+eyeQuat.w*rel);
    float z=-q.z;
    vec2 clip=(2.*q.xy-z*(bounds.yw+bounds.xz))/(bounds.yw-bounds.xz);
    gl_Position=vec4(clip,z-.036,z);
    rock=geology;rangeTop=ridge;
})GLSL";
constexpr const char* FJORD_FS=R"GLSL(#version 300 es
precision highp float;
in vec3 rock;
in vec2 rangeTop;
uniform highp sampler2DArray weatherMap,rockMaps;
uniform float emberTide,seconds;
uniform vec4 squall;
out vec4 C;
void main(){
    float near=rangeTop.x;
    float height=rock.y;
    float top=rangeTop.y;
    vec2 st=vec2(rock.x+.091*height,height);
    vec2 uv=st*vec2(1.47,1.31)+near*vec2(.45,.71);
    float joint=texture(weatherMap,vec3(uv,3.)).b;
    vec2 grain=mat2(1.91,.54,-.58,2.13)*st+.031*joint+.37*near;
    vec4 block=texture(rockMaps,vec3(grain,2.));
    vec3 veins=texture(rockMaps,vec3(grain,3.)).xyz-.5;
    float edge=smoothstep(.84,1.,top);
    float rough=clamp(.19+.89*block.g+joint*.58+.73*veins.y-.67*sign(rock.x)*veins.x,.06,1.45);
    float crown=max(.0,rough-.55)*edge;
    float exposure=(.14+.66*rock.z+.27*top)*rough;
    vec3 shale=mix(vec3(.067,.121,.170),vec3(.010,.022,.037),near);
    vec3 face=shale+vec3(.086,.145,.164)*exposure*(.43+.64*near);
    face+=vec3(.14,.196,.223)*crown*(.32+.81*rock.z);
    face*=.74+.32*block.a+.15*joint;
    // Fog is shallow in the near rocks and accumulates behind each pass.
    // The upper and lower filaments drift at different angular speeds.
    vec2 fogUV=st*vec2(.91,4.76)+vec2(.27*near-(.0032+.0042*near)*seconds,.23*near);
    vec2 fog=texture(weatherMap,vec3(fogUV,0.)).ba;
    float fogHeight=.024+.046*fog.x+.017*fog.y;
    float hollow=1.-smoothstep(.0,fogHeight+.052*(1.-near),height);
    float streamer=1.-smoothstep(.004,.042,abs(height-.071-.035*fog.y));
    float haze=(.54+.77*fog.x+.39*fog.y)*hollow+streamer*.27*fog.y;
    vec3 air=vec3(.153,.265,.294)+squall.z*vec3(.073,.094,.155);
    face=mix(face,air,clamp((.81-.32*near)*haze,0.,.91));
    face+=vec3(.037,.053,.077)*squall.z*exposure;
    float alpha=emberTide*(1.-smoothstep(.887,1.04,abs(rock.x)));
    C=vec4(face*alpha,alpha);
})GLSL";

struct Fjord164{
    WorldLayer pass;
    GLuint grid=0,verts=0,faces=0;
    GLsizei count=0;
    GLint storm=-1;
    void create(){
        pass.create(FJORD_VS,FJORD_FS);if(!pass.id)return;
        glUseProgram(pass.id);
        glUniform1i(glGetUniformLocation(pass.id,"weatherMap"),2);
        glUniform1i(glGetUniformLocation(pass.id,"rockMaps"),0);
        storm=glGetUniformLocation(pass.id,"squall");
        const auto *mesh=stillfield_tide164+1024*1024*4;
        GLuint n=0;
        std::memcpy(&n,mesh,4);std::memcpy(&count,mesh+4,4);
        glGenVertexArrays(1,&grid);glBindVertexArray(grid);
        glGenBuffers(1,&verts);glBindBuffer(GL_ARRAY_BUFFER,verts);
        glBufferData(GL_ARRAY_BUFFER,n*32,mesh+8,GL_STATIC_DRAW);
        for(int i=0;i<3;i++){
            glVertexAttribPointer(i,i==2?2:3,GL_FLOAT,GL_FALSE,32,(void*)uintptr_t(i*12));
            glEnableVertexAttribArray(i);
        }
        glGenBuffers(1,&faces);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,faces);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,count*2,mesh+8+n*32,GL_STATIC_DRAW);
        glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,0);
        __android_log_print(ANDROID_LOG_INFO,TAG,"Ember Tide fjord %d triangles",count/3);
    }
    void draw(const Picture&s,const XrPosef&e,const XrFovf&f,const OffshoreCell&cell){
        if(!count||tideMix.amount<=0.f)return;
        pass.set(s,e,f);glUniform4fv(storm,1,cell.state);
        glBindVertexArray(grid);glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_SHORT,nullptr);
        glBindVertexArray(vao);
    }
    void clear(){
        pass.clear();glDeleteBuffers(1,&verts);glDeleteBuffers(1,&faces);glDeleteVertexArrays(1,&grid);
        verts=faces=grid=0;count=0;storm=-1;
    }
};
