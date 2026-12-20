R"GLSL(
// Both the direct view and the reflected ray look toward the same distant
// cell. A tangent coordinate avoids a longitude seam when the viewer turns.
uniform highp sampler2DArray weatherMap;
uniform vec4 squall; // sin and cos of bearing, internal light, near-bank shear
vec3 offshoreSky(vec3 sky,vec3 ray,vec2 warp,float blur){
    float facing=dot(ray.xz,vec2(squall.x,-squall.y));
    if(ray.y<-.037||ray.y>.308||facing<.651)return sky;
    float crossWind=dot(ray.xz,squall.yx);
    vec2 p=vec2(.5+crossWind*.806,(ray.y+.026)*3.025);
    float gate=smoothstep(.651,.728,facing)*smoothstep(-.037,.018,ray.y);
    p+=warp*vec2(.018,.029);
    vec2 uv=clamp(p,vec2(.001,.009),vec2(.999,.988));
    vec4 core=textureLod(weatherMap,vec3(uv.x,.5*uv.y,1.),blur);
    // A lower ragged shelf moves across the rain independently of the anvil.
    vec2 q=clamp(p+vec2(squall.w,.018*squall.w)+warp.yx*vec2(.025,.034),
                 vec2(.001,.009),vec2(.999,.988));
    vec4 ledge=textureLod(weatherMap,vec3(q.x,.5+.5*q.y,1.),blur);
    vec3 pearl=vec3(.185,.203,.241);
    vec3 blue=vec3(.245,.295,.418)*squall.z;
    vec3 layer=sky*(1.-core.r)+vec3(.065,.077,.111)*core.r+pearl*core.g+blue*core.b;
    float rain=clamp(core.a+.62*ledge.a,0.,1.);
    vec3 curtain=vec3(.052,.069,.107)+blue*.61;
    layer=mix(layer,curtain,rain*.94);
    layer=layer*(1.-ledge.r)+vec3(.055,.067,.098)*ledge.r+
          pearl*ledge.g*.59+blue*ledge.b*.19;
    // Slanting rain catches the cool interior glow below the dark shelf.
    // Mist scatters along the horizon, softening the silhouette at its base.
    float fall=(1.-smoothstep(.024,.094,ray.y))*rain;
    layer+=fall*(vec3(.046,.060,.083)+blue*.61);
    layer=mix(layer,vec3(.14,.155,.189),.26*(1.-smoothstep(0.,.135,ray.y))*
              max(rain,ledge.r));
    return mix(sky,layer,gate);
}
)GLSL"
