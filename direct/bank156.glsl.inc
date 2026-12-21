R"GLSL(
// Both the direct view and the reflected ray look toward the same distant
// cell. A tangent coordinate avoids a longitude seam when the viewer turns.
uniform highp sampler2DArray weatherMap;
uniform vec4 squall; // sin and cos of bearing, internal light, near-bank shear
uniform float emberTide;
// Same bearing, gathering folds and colour in the sky and its reflection.
// Layer 3 packs both emission heights and the cliff reflection envelope.
// Angular drift goes to zero at the pole. Head translation never moves it.
vec3 polarVeil(vec3 sky,vec3 ray,float blur){
    if(emberTide<=0.||ray.y<-.015||ray.y>.975)return sky;
    float az=atan(ray.x,-ray.z);
    float x=az*.318309886;
    float h=max(.002,ray.y);
    // At surf roughness only the broad features survive filtering.
    // The alpha channel contains the reflection skyline by bearing.
    if(blur>1.){
        vec4 field=textureLod(weatherMap,vec3(.5+x,clamp(h,.017,.953),3.),blur);
        vec3 cold=sky*vec3(.60,.78,.94)+vec3(.0,.018,.032);
        cold+=(vec3(.125,.736,.488)*field.r+vec3(.218,.155,.473)*field.g)
              *smoothstep(.06,.22,h);
        float mask=smoothstep(.04,.40,-ray.z)*smoothstep(.0,.054,.5*field.a-h);
        return mix(sky,mix(cold,vec3(.019,.053,.077),mask),emberTide);
    }
    float side=cos(az);
    float phase=seconds*.057;
    float curl=sin(az*6.+phase+.49*sin(az*10.-.71*phase));
    float lean=.082*(h-.33)*sin(az*4.-.3*phase);
    vec2 uv=vec2(.5+x+lean+.011*curl+.014*sin(.53*phase+az*2.),
                  h+.025*curl+.024*sin(4.*az-.31*phase)+.082*(side-1.));
    vec4 veil=textureLod(weatherMap,vec3(uv.x,clamp(uv.y,.004,.994),3.),blur);
    float scale=smoothstep(.04,.18,h)*(1.-smoothstep(.82,.975,h));
    float brume=.83+.17*sin(phase+az*8.);
    vec3 shine=vec3(.110,.740,.480)*veil.r+vec3(.270,.127,.464)*veil.g;
    // The hem has a thin green core and a diffuse blue-violet crown.
    if(blur<1.){
        vec2 filaments=textureLod(weatherMap,vec3(uv.x+.017*sin(7.*az-.83*phase)+.028*h,
                                 clamp(uv.y*1.08+.012,.004,.993),3.),.0).rg;
        shine*=.69+.67*filaments.r;
        shine+=vec3(.087,.245,.178)*filaments.r+vec3(.097,.066,.148)*filaments.g;
    }
    vec3 deep=sky*vec3(.67,.78,.94)+vec3(.0,.018,.032);
    vec3 result=deep+shine*(scale*brume*(.81+.19*side));
    return mix(sky,result,emberTide*(1.-smoothstep(.86,.975,h)));
}
vec3 offshoreSky(vec3 sky,vec3 ray,vec2 warp,float blur,bool realBay,vec3 origin){
    float facing=dot(ray.xz,vec2(squall.x,-squall.y));
    if(ray.y<-.037||ray.y>.308||facing<.651)return sky;
    float crossWind=dot(ray.xz,squall.yx);
    vec2 p=vec2(.5+crossWind*.806,(ray.y+.026)*3.025);
    float gate=smoothstep(.651,.728,facing)*smoothstep(-.037,.018,ray.y);
    // Advect the upper lobes and underside at different velocities. The
    // same light and wind field are visible in the reflected ray.
    float stormTime=seconds;
    vec2 shear=vec2(.0073,-.0018)*stormTime;
    // The reflected bank already has a large roughness footprint.
    // Reuse the wind sample there instead of resolving individual shafts.
    vec4 billow=blur>2.?vec4(0.,0.,warp+.38):
        textureLod(weatherMap,vec3(p*vec2(.73,.41)-shear,0.),blur+.61);
    vec2 driftWarp=vec2(billow.b-.41,billow.a-.30);
    p+=warp*vec2(.009,.013)+driftWarp*vec2(.018,.041);
    // Project the upper storm and lower cloud deck at separate ranges.
    // Origin is the actual per-eye camera or the point on the moving wave.
    vec2 lower=p;
    if(realBay){
        vec2 shift=vec2(dot(origin.xz,squall.yx)*.806,origin.y*3.025);
        vec2 tilt=vec2(crossWind*.806,ray.y*3.025)*dot(origin.xz,vec2(squall.x,-squall.y));
        p+=(shift-tilt)/3200.;
        lower+=(shift-tilt)/930.;
    }
    vec2 uv=clamp(p,vec2(.001,.009),vec2(.999,.988));
    vec4 core=textureLod(weatherMap,vec3(uv.x,.5*uv.y,1.),blur);
    // A lower ragged shelf moves across the rain independently of the anvil.
    vec2 q=clamp(lower+vec2(squall.w,.052*squall.w)+warp.yx*vec2(.014,.019)-driftWarp.yx*vec2(.027,.051),
                 vec2(.001,.009),vec2(.999,.988));
    vec4 ledge=textureLod(weatherMap,vec3(q.x,.5+.5*q.y,1.),blur);
    float structure=(billow.a-.31)*.101+(billow.b-.38)*.033;
    vec3 pearl=vec3(.189,.217,.279);
    vec3 blue=vec3(.245,.295,.418)*squall.z;
    vec3 layer=sky*(1.-core.r)+vec3(.065,.077,.111)*core.r+pearl*core.g+blue*core.b;
    layer+=vec3(.69,.85,1.)*structure*core.r*(.28+core.g);
    float rain=clamp(core.a+.84*ledge.a,0.,1.);
    vec3 curtain=vec3(.052,.069,.107)+blue*.61;
    layer=mix(layer,curtain,rain*.94);
    layer=layer*(1.-ledge.r)+vec3(.055,.067,.098)*ledge.r+
          pearl*ledge.g*.59+blue*ledge.b*.19;
    // Slanting rain catches the cool interior glow below the dark shelf.
    // Mist scatters along the horizon, softening the silhouette at its base.
    float fall=(1.-smoothstep(.026,.127,ray.y))*rain;
    if(blur>2.)layer+=fall*(vec3(.078,.106,.145)+blue*.73);
    else if(fall>.002){
        // Fall streaks move down the sloping columns. No per-frame random
        // samples or exposure spikes. Use a softer footprint on water.
        float slant=crossWind+.29*ray.y;
        vec2 column=vec2(slant*3.71-.026*stormTime,ray.y*1.67+.087*stormTime);
        vec4 shaft=textureLod(weatherMap,vec3(column,0.),blur+1.91);
        float curtain=.54+.76*shaft.b+.71*shaft.a;
        vec3 lit=vec3(.078,.106,.145)+blue*.73;
        layer+=fall*lit*curtain;
    }
    layer=mix(layer,vec3(.14,.155,.189),.26*(1.-smoothstep(0.,.135,ray.y))*
              max(rain,ledge.r));
    if(realBay){
        float low=1.-smoothstep(-.008,.105,ray.y);
        float air=low*(.18+.41*rain)*(.72+.7*core.g);
        // Haze in front of the rain and behind the opaque rock silhouettes.
        layer=mix(layer,vec3(.16,.18,.224)+blue*.45,air);
    }
    // Tint only the cloud. A wash over the entire angular lookup
    // rectangle would draw the top of the atlas across the aurora.
    float tint=emberTide*clamp(core.r+ledge.r+rain,0.,1.);
    layer=mix(layer,layer*vec3(.72,1.04,1.05)+vec3(.017,.048,.052)*rain,tint);
    gate*=1.-emberTide*smoothstep(.263,.302,ray.y);
    return mix(sky,layer,gate);
}
)GLSL"
