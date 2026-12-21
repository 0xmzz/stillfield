#pragma once
// Draw the upper 264 bitmap rows in the same fixed world plane as Tools.
// No full-screen fragment pass when the hands are at rest.
constexpr const char* TRACK_VS=R"GLSL(#version 300 es
precision highp float;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
uniform bool expanded;
out vec2 at;
void main(){
    int k=gl_VertexID%6;
    at=vec2(k==1||k==2||k==4?1.:0.,k==2||k==4||k==5?(expanded?1.:264./896.):0.);
    vec3 u=vec3((at.x-.5)*5.5,(.5-at.y)*(5.5*896./1536.),-6.)-eyePos;
    vec3 v=u+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,u)+eyeQuat.w*u);
    vec2 l=bounds.xz,r=bounds.yw;
    gl_Position=vec4((2.*v.xy+v.z*(r+l))/(r-l),-v.z-.10,-v.z);
}
)GLSL";
constexpr const char* TRACK_FS=R"GLSL(#version 300 es
precision highp float;
uniform sampler2D hudTex;
uniform vec3 cursor; // HUD position and activity opacity
uniform float toolsReady; // deliberate hover dwell, separate from pointer visibility
in vec2 at;
out vec4 C;
void main(){
    vec4 h=texture(hudTex,at);
    vec2 p=(at-.5)*vec2(5.5,-5.5*896./1536.);
    if(at.y>264./896.)h*=cursor.z;
    float r=length(p-cursor.xy);
    bool button=abs(p.x-1.77)<.54&&abs(p.y)<.36;
    if(button&&toolsReady<.5)h=vec4(0.);
    bool hot=cursor.z>0. && toolsReady>.5 && abs(cursor.x-1.77)<=.52 && abs(cursor.y)<=.34;
    if(hot&&abs(p.x-1.77)<.515&&abs(p.y)<.328){
        h.rgb+=h.a*vec3(.21,.105,.032);
    }
    if(cursor.z>0. && r<.09){
        vec3 ink=hot?vec3(.62,1.,.86):vec3(1.,.85,.56);
        float ring=1.-smoothstep(.007,.015,abs(r-.056));
        float k=cursor.z*(1.-smoothstep(.075,.09,r));
        h=mix(h,vec4(mix(vec3(.029,.031,.044),ink,max(ring,1.-smoothstep(.013,.024,r))),1.),k);
    }
    if(h.a<.002)discard;
    C=vec4(displayColor(h.rgb/h.a)*h.a,h.a);
}
)GLSL";
