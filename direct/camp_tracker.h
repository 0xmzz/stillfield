#pragma once
// Draw the upper 192 bitmap rows in the same fixed world plane as Tools.
// No full-screen fragment pass when the hands are at rest.
constexpr const char* TRACK_VS=R"GLSL(#version 300 es
precision highp float;
uniform vec3 eyePos;
uniform vec4 eyeQuat,bounds;
out vec2 at;
void main(){
    int k=gl_VertexID%6;
    at=vec2(k==1||k==2||k==4?1.:0.,k==2||k==4||k==5?192./896.:0.);
    vec3 u=vec3((at.x-.5)*5.5,(.5-at.y)*(5.5*896./1536.),-6.)-eyePos;
    vec3 v=u+2.*cross(-eyeQuat.xyz,cross(-eyeQuat.xyz,u)+eyeQuat.w*u);
    vec2 l=bounds.xz,r=bounds.yw;
    gl_Position=vec4((2.*v.xy+v.z*(r+l))/(r-l),-v.z-.10,-v.z);
}
)GLSL";
constexpr const char* TRACK_FS=R"GLSL(#version 300 es
precision highp float;
uniform sampler2D hudTex;
in vec2 at;
out vec4 C;
void main(){
    vec4 h=texture(hudTex,at);
    if(h.a<.002)discard;
    C=vec4(displayColor(h.rgb/h.a)*h.a,h.a);
}
)GLSL";
