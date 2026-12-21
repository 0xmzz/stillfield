#pragma once
#include <algorithm>
#include <cmath>
// Three sections per split follow the same coordinates as make_timber.py.
// Heat, irreversible char and gas release are visual approximations.
struct Combustion {
    struct Axis {float ax,az,bx,bz,lag;};
    static constexpr Axis axes[8]={
        {-.43f,-.29f,.415f,-.139f,4.6f},{.251f,-.39f,.116f,.433f,6.1f},
        {-.413f,.257f,.332f,.162f,3.8f},{-.327f,.394f,-.092f,-.269f,1.9f},
        {.405f,.264f,-.227f,-.285f,7.3f},{-.401f,-.104f,.259f,.042f,3.2f},
        {-.27f,.332f,.109f,-.125f,.78f},{-.364f,.29f,.129f,.34f,.93f}};
    // The four public channels remain temperature, char, released gas and
    // fresh air. These side channels let the renderer distinguish dry ash,
    // spent fuel and active fissures without changing the existing ABI.
    float parts[24][4]={};
    float ash[24]={};
    float fuelLoss[24]={};
    float fissure[24]={};
    // Hot, dried surface capable of supplying a flame. The wood stays
    // primed while air strips away the visible burning gas (parts[][2]).
    float primed[24]={};
    float scorch[24]={};
    float starterFuel=0.f;
    // The thin left stick and two sites along the crosswise split. These
    // are the same physical points used by the mesh, gas field and lights.
    static constexpr float sites[3][3]={
        {-.218f,.230f,.272f},{-.012f,.211f,.208f},{.16f,.234f,.184f}};
    float roots[3][4]={}; // xyz in hearth space, w released gas
    float lobes[4]={}; // left, right, near, far
    float last=-1;
    static float sat(float x){return std::clamp(x,0.f,1.f);}
    static float ease(float x){x=sat(x);return x*x*(3.f-2.f*x);}
    static float along(int id,float x,float z){
        auto a=axes[id];float dx=a.bx-a.ax,dz=a.bz-a.az;
        return sat(((x-a.ax)*dx+(z-a.az)*dz)/(dx*dx+dz*dz));
    }
    void step(float time,float bed,float heat,float flash,float jet,float target,float fade,float quench,
              float facingX=0.f,float facingZ=1.f){
        if(!std::isfinite(time)||time==last)return;
        if(time<last)*this=Combustion{};
        const bool start=last<0;
        float dt=start?0:std::min(.12f,time-last);
        last=time;
        // A pre-lit twig buys time to settle on launch, then exhausts
        // itself. It cannot restart when the pressure or clock pauses.
        starterFuel=start?sat(1.f-2.f*bed):starterFuel*std::exp(-dt*(.036f+.28f*jet+.12f*fade));
        float old[24],front[24],sums[4]={},weights[4]={};
        for(int i=0;i<24;i++){old[i]=parts[i][0];front[i]=primed[i];}
        for(int i=0;i<24;i++){
            int id=i/3,k=i%3;
            auto a=axes[id];
            float u=.11f+.39f*k, x=a.ax+u*(a.bx-a.ax),z=a.az+u*(a.bz-a.az);
            float contact=std::exp(-6.f*(x*x+z*z));
            float lateral=x*facingZ-z*facingX-target;
            // Keep a breath's hot spot local. The seventh split is narrow
            // and oblique to the stream. Its neighbours shield one side.
            float air=jet*std::exp(-52.f*lateral*lateral)*(.84f+.42f*(x*facingX+z*facingZ));
            if(id==6)air*=.72f;
            float conduction=.5f*(old[i-(k>0)]+old[i+(k<2)]);
            // A small piece of lit kindling opens the scene. The rest of
            // the stack has no permanent pilot. Heat crosses the joints
            // where the sticks touch, then travels along the grain.
            float neighbours=std::max(front[i-(k>0)],front[i+(k<2)]);
            float coupling=i==6?front[18]:i==7?std::max(front[19],front[22]):
                           i==8?front[12]:i==18?.55f*front[6]:i==19?front[7]:
                           i==12?front[8]:i==22?front[7]:0.f;
            float tinder=id==6?.18f:id==7?.12f:0.f;
            float starter=i==19?.56f:i==18?.42f:i==7?.40f:i==22?.32f:0.f;
            // A section dries first, then loses combustible mass. The last
            // pockets stay warm as glowing char instead of restarting as a
            // uniform orange surface.
            float fuelAvailable=sat(1.f-fuelLoss[i]);
            float remaining=.28f+.72f*fuelAvailable;
            // Kindling is local fuel, not a permanent pilot.  In particular,
            // a spent section must not spring back to life just because a
            // later gust happens to cross it.
            float starterTerm=starter*starterFuel*fuelAvailable;
            float base=std::max(starterTerm,
                sat((.026f+(.60f+tinder)*bed+.25f*heat+.16f*flash*(.24f+.76f*parts[i][3]))*
                    (.18f+.91f*contact)*remaining));
            float *p=parts[i];
            // Contact transfer is intentionally slower than along-grain heat;
            // pockets on a split catch on their own staggered clock.
            float transfer=(.093f*neighbours+.10f*coupling)*remaining;
            // Air only fans an already prepared bed. A naked/cold surface
            // should not become a fresh flame merely because a gust crosses
            // the scene.
            float airHeat=.85f*air*sat(1.6f*bed)*(1.f-.34f*fuelLoss[i]);
            float want=sat((base*.84f+.16f*conduction+transfer)*(1.f-.83f*fade)+
                          airHeat);
            if(start)p[0]=std::max(base,starter)*(1.f-.83f*fade);
            else{
                float tau=want>p[0]?a.lag/(1.f+6.f*air):4.f+1.4f*a.lag;
                p[0]+=(want-p[0])*(-std::expm1(-dt/tau));
            }
            p[3]+=(air-p[3])*(-std::expm1(-dt*(air>p[3]?11.f:1.75f)));
            float threshold=.213f+.014f*a.lag+.035f*std::sin(17.31f*i+.6f)+
                           (id==6?.035f:0.f);
            float active=sat((p[0]-threshold)*2.12f);
            float dry=ease((p[0]-threshold+.09f*front[i])/.325f);
            float ignition=1.28f+.24f*a.lag;
            ignition/=1.f+3.1f*air+1.47f*coupling+.64f*neighbours;
            if(id==6)ignition*=1.7f;
            float tau=dry>primed[i]?ignition:1.04f;
            primed[i]=start?dry:primed[i]+(dry-primed[i])*(-std::expm1(-dt/tau));
            float sear=primed[i]*ease((p[0]-.29f)/.46f);
            scorch[i]+=std::max(0.f,sear-scorch[i])*(-std::expm1(-dt*(.47f+.82f*air)));
            float localJet=sat(air);
            // Ash accumulates over a quiet interval and is stripped from the
            // exposed face by a gust. It deliberately lags temperature.
            float ashSet=dt*active*(.0035f+.0095f*p[1])*
                         (1.f-.30f*localJet)*(1.f-.58f*quench);
            float ashLift=dt*(.52f*localJet+.16f*localJet*localJet);
            ash[i]=sat(ash[i]+ashSet*(1.f-ash[i])-ashLift*ash[i]);
            // Burning removes fuel slowly compared with the visible flame.
            // This preserves a few believable inner pockets across repeated
            // sets; the monotonic loss still prevents a spent face relighting.
            fuelLoss[i]=sat(fuelLoss[i]+dt*active*
                            (.0011f+.0038f*p[3]+.0018f*heat)*
                            (1.f-.65f*localJet)*(1.f-fuelLoss[i]));
            float exposed=(1.f-.72f*ash[i])*(1.f-.20f*fuelLoss[i]);
            fissure[i]=sat(fissure[i]+dt*(active*(.010f+.022f*p[3])+
                                          .018f*localJet)*(1.f-fissure[i]));
            p[1]=sat(p[1]+dt*active*(.004f+.013f*p[3]+.005f/(a.lag+.1f))*
                     (1.f-p[1])*(.62f+.38f*exposed));
            // On release the hottest fissure catches first. A warm section
            // away from the strike takes longer to build its own column.
            // A hard gust strips a young flame, but fans a genuinely hot coal
            // back into a local pocket. Char/scorch gate the airflow response,
            // so fresh cold wood cannot be relit by a gust alone.
            float hotCoal=ease((.94f*p[1]+.22f*scorch[i]-.24f)/.62f);
            float gustOxygen=1.f-.78f*ease((air-.24f)/.64f)*(1.f-hotCoal);
            float oxygen=(1.f-ease((quench-.055f)/.72f))*gustOxygen;
            // Gas is combustible material, so it reaches zero on spent wood
            // even when the surface is still warm or carrying ash.
            float gas=active*(.17f+.83f*primed[i])*(1.f-.57f*p[1])*oxygen*
                      fuelAvailable*fuelAvailable*(.72f+.28f*exposed)*(1.f-fade);
            float speed=gas>p[2]?1.45f+4.4f*p[3]+1.7f*air:6.7f+12.f*quench;
            p[2]=start?gas:p[2]+(gas-p[2])*(-std::expm1(-dt*speed));
            for(int j=0;j<4;j++){
                float a0=j==0?-.22f:j==1?.24f:j==2?.08f:-.12f;
                float b0=j==0?.09f:j==1?-.06f:j==2?.17f:-.20f;
                float w=std::exp(-34.f*((x-a0)*(x-a0)+(z-b0)*(z-b0)));
                sums[j]+=w*p[2];weights[j]+=w;
            }
        }
        for(int j=0;j<4;j++)lobes[j]=sat(sums[j]*1.65f/weights[j]);
        for(int j=0;j<3;j++){
            for(int c=0;c<3;c++)roots[j][c]=sites[j][c];
            roots[j][3]=site(j,2);
        }
    }
    float site(int j,int channel) const {
        int id=j==0?6:2;
        float t=along(id,sites[j][0],sites[j][2]);
        float f=std::clamp((t-.11f)/.39f,0.f,1.999f);
        int i=id*3+int(f);
        return parts[i][channel]+(parts[i+1][channel]-parts[i][channel])*(f-int(f));
    }
};
