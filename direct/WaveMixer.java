package dev.stillfield.direct;

/** Streaming local ambience and the optional stereo wood-fire recordings. */
final class WaveMixer {
    static final int RATE=24000;
    private static final double STEP=2*Math.PI/RATE;
    // The feature stream already has attack/release smoothing. Interpolate
    // between audio buffers without leaving a long tail after input loss.
    private static final double GLIDE=1-Math.exp(-1.0/(RATE*.028));
    // The gust must track a puff immediately. The world around it dissolves
    // between phases more slowly, over roughly one second to 95% of target.
    private static final double SCENE_GLIDE=1-Math.exp(-1.0/(RATE*.34));
    private static final int ATTACK=3*RATE, RELEASE=3*RATE/2, MORPH=5*RATE/2;
    private boolean headphones;
    private int requested, ramp, length, morph;
    private double level, from, bedPhase, pulsePhase, leftPhase, rightPhase;
    private double motifOne, motifTwo, motifThree, bloomPhase;
    private double reactiveOne, reactiveTwo, reactiveThree, reactivePulse;
    private double responseTarget, responseLevel, responseRate, responseDepth, toneColor, responseBloomTarget, responseBloom;
    private double campTarget, campLevel, campWind, campHeat, campDusk, campPan;
    private double campCatchTarget, campCatch, campCatchInput, fireTick;
    // Phase shaping stays in the mixer so the scene can change continuously
    // without retriggering a track or manufacturing a heartbeat cue.
    private double stageQuiet,stageQuietTarget,stageSnap,stageSnapTarget;
    private double stageShore,stageShoreTarget,stageFire,stageFireTarget;
    private double surfTarget, surfLevel, surfL, surfR;
    // SongPlayer anchors the audio cursor to a predicted presentation time
    // on the same monotonic clock as the native spark shader.
    private double sparkClock;
    private boolean anchored;
    private static final double[] SPARK_TIMES={2.40,8.60,14.70,23.90,31.70,42.80,50.10,58.60};
    private static final double[] SPARK_PANS={-.72,.38,-.16,.64,-.51,.18,.77,-.32};
    void presentAt(long nanoTime,int queuedFrames){
        double at=(nanoTime%64_000_000_000L)*1.e-9+Math.max(0,queuedFrames)/(double)RATE;
        double delta=at-sparkClock;
        delta-=Math.rint(delta/64.)*64.;
        sparkClock+=(!anchored||Math.abs(delta)>.09)?delta:.08*delta;
        sparkClock-=64.*Math.floor(sparkClock/64.);
        surfClip.lock(sparkClock,anchored&&surfLevel>.0005);
        anchored=true;
    }
    static double sparkPulseAt(double clock,double event){
        double age=clock-event;
        if(age<-.014||age>.195)return 0;
        if(age<0)return Math.exp(340.*age);
        return Math.exp(-37.*age)+.34*Math.exp(-Math.abs(age-.047)*117.);
    }
    // Each recording has its own clock and wraps into itself over 1.25s.
    // The clips never hard-switch. The long burn and shorter bursts of
    // crackle drift relative to one another over successive sets.
    private static final class FireLoop {
        short[] data;
        int pos,frames,fade;
        double l,r;
        void load(short[] pcm){
            data=pcm;frames=data==null?0:data.length/2;pos=0;
            fade=Math.min(RATE*5/4,frames/4);
        }
        void next(){
            if(frames<8){l=r=0;return;}
            int i=pos*2;
            l=data[i]/32768.;r=data[i+1]/32768.;
            int j=pos-(frames-fade);
            if(j>=0){
                double k=ease((j+1.)/fade);
                l+=(data[2*j]/32768.-l)*k;
                r+=(data[2*j+1]/32768.-r)*k;
            }
            if(++pos==frames)pos=fade;
        }
    }

    /** Captured shore loop, sampled from the same 64-second clock as sparks. */
    private static final class SurfLoop {
        short[] data;
        int frames;
        double cursor,old,step=1;
        int blend;
        static final int CROSS=RATE/32;
        void load(short[] pcm){
            data=pcm!=null&&pcm.length==64*RATE*2?pcm:null;
            frames=data==null?0:data.length/2;reset();
        }
        void reset(){cursor=old=0;step=1;blend=0;}
        void lock(double time,boolean audible){
            if(frames==0)return;
            double target=time*RATE;
            double error=target-cursor;
            error-=Math.rint(error/frames)*frames;
            // Glide through ordinary queue jitter rather than skipping PCM
            // samples at buffer boundaries. Crossfade after a true stall.
            if(!audible||Math.abs(error)>RATE*.042){
                old=cursor;blend=audible?CROSS:0;cursor=target;step=1;
            }else step=1+Math.max(-.004,Math.min(.004,error/(.30*RATE)));
        }
        double sample(double p,int channel){
            int i=(int)p,j=i+1==frames?0:i+1;
            double f=p-i;
            return (data[2*i+channel]*(1-f)+data[2*j+channel]*f)/32768.;
        }
        double channel(int ch){
            double x=sample(cursor,ch);
            return blend>0?x+(sample(old,ch)-x)*ease((double)blend/CROSS):x;
        }
        void advance(){
            cursor+=step;if(cursor>=frames)cursor-=frames;
            if(blend>0){blend--;old+=1;if(old>=frames)old-=frames;}
        }
    }

    // Sixth-order Butterworth crossover on built-in speakers. Keep the
    // soft impact and treble crackle, recess the band used to verify breath.
    private static final class Section {
        private final double b0,b1,b2,a1,a2;
        private double z1,z2;
        Section(double hz,double q,boolean high){
            double c=Math.cos(STEP*hz),a=Math.sin(STEP*hz)/(2*q),scale=1/(1+a);
            b0=b2=(1+(high?c:-c))*.5*scale;
            b1=high?-2*b0:2*b0;a1=-2*c*scale;a2=(1-a)*scale;
        }
        double process(double x){
            double v=x*b0+z1;z1=x*b1-v*a1+z2;z2=x*b2-v*a2;return v;
        }
        void reset(){z1=z2=0;}
    }
    private static final class HearthChannel {
        private final Section lo1=new Section(420,.51764,false),lo2=new Section(420,.70711,false),
                lo3=new Section(420,1.93185,false),hi1=new Section(6900,.51764,true),
                hi2=new Section(6900,.70711,true),hi3=new Section(6900,1.93185,true);
        double process(double x,boolean headphones){
            // No sharp transient can drive the PCM limiter at normal gain.
            double dry=x/Math.sqrt(1+24*x*x);
            if(headphones)return dry*.91;
            double bass=lo3.process(lo2.process(lo1.process(dry))),detail=hi3.process(hi2.process(hi1.process(dry)));
            double wet=.94*bass+.79*detail;
            // Keep crest headroom on rare coincident snaps, before the
            // common output limiter. The detector gate sees the final mix.
            if(Math.abs(wet)<=.165)return wet;
            double over=Math.abs(wet)-.165;
            return Math.copySign(.165+.086*over/(.086+over),wet);
        }
        void reset(){lo1.reset();lo2.reset();lo3.reset();hi1.reset();hi2.reset();hi3.reset();}
    }
    private final FireLoop ashClip=new FireLoop(),logClip=new FireLoop();
    private final SurfLoop surfClip=new SurfLoop();
    private final HearthChannel leftFire=new HearthChannel(),rightFire=new HearthChannel();
    private final HearthChannel leftSurf=new HearthChannel(),rightSurf=new HearthChannel();
    private int woodSeed=0x70de341;
    private double fireL,fireR,campBalance,airSpeed,coalDark,woodHeat,crackle,grain,previous,snapPan;
    private final Band emberAir=new Band(),emberBody=new Band();
    private double woodNoise(){
        woodSeed=woodSeed*1664525+1013904223;return woodSeed/2147483648.;
    }
    private void fireFrame(){
        fireL=fireR=0;
        if(campLevel<.0005&&campTarget==0)return;
        campBalance+=(campPan-campBalance)*GLIDE;
        airSpeed+=(campWind-airSpeed)*GLIDE;
        // Stage quieting gently exposes coals without freezing the recorded
        // shoreline or introducing a beat.
        coalDark+=(Math.max(campDusk,stageQuiet*.22)-coalDark)*GLIDE;
        woodHeat+=(campHeat-woodHeat)*GLIDE;
        ashClip.next();logClip.next();
        double source=woodNoise();
        double puff=emberAir.process(source,.186,.035),rumble=emberBody.process(woodNoise(),.123,.023);
        double hot=woodHeat*(1-.65*coalDark);
        double burst=0,burstPan=0;
        for(int i=0;i<SPARK_TIMES.length;i++){
            double d=sparkClock-SPARK_TIMES[i];
            if(d<-.014||d>.195)continue;
            burst=sparkPulseAt(sparkClock,SPARK_TIMES[i]);
            burstPan=SPARK_PANS[i];
            break;
        }
        if(woodNoise()>1.-2*(1.9+3.1*hot+5.6*campCatch)/RATE){
            crackle=(.052+.044*woodNoise()+.047*campCatch)*stageSnap;snapPan=.49*woodNoise();
        }
        previous=grain;grain+=.66*(woodNoise()-grain);
        double tick=(grain-.55*previous)*(crackle+.015*fireTick*stageSnap);
        // A short, zero-mean resin snap and a smaller follow-up splinter.
        double pop=(grain-.86*previous+.28*puff)*burst*
                   (.107+.062*hot+.083*airSpeed+.049*campCatch)*(1.-.78*coalDark)*stageSnap;
        crackle*=.9938;
        double fireBody=(.12+.057*hot+.13*campCatch)*rumble;
        double rush=(.29*airSpeed+.13*campCatch+.105*fireTick)*puff*stageSnap;
        double stereo=campBalance*(.50*airSpeed+.28*campCatch);
        double night=1-.50*coalDark;
        double burn=(.67+.12*hot+.17*campCatch)*night*stageFire;
        double ash=.44+.10*coalDark+.10*campCatch;
        double left=logClip.l*burn+ashClip.l*ash+fireBody*night+
                (rush+.22*ashClip.l*airSpeed)*(1-stereo)+tick*(1-snapPan)+pop*(1-burstPan);
        double right=logClip.r*burn+ashClip.r*ash+fireBody*night+
                (rush+.22*ashClip.r*airSpeed)*(1+stereo)+tick*(1+snapPan)+pop*(1+burstPan);
        // Leave space for the surf without increasing speaker spill into the mic.
        double fireGain=campLevel*(headphones?1:.69)*stageFire;
        fireL=fireGain*leftFire.process(left,headphones);
        fireR=fireGain*rightFire.process(right,headphones);
    }
    private void surfFrame(){
        surfLevel+=(surfTarget-surfLevel)*GLIDE;
        if(surfClip.frames<2||surfLevel<.00001){surfL=surfR=0;return;}
        double l=surfClip.channel(0),r=surfClip.channel(1);surfClip.advance();
        // Keep the speaker route away from the breath-sensitive upper band.
        // Quieter surf within the sheltered cove. Keep all recorded onsets.
        double gain=(headphones?.35:.38)*stageShore;
        surfL=surfLevel*gain*(headphones?l:leftSurf.process(l,false));
        surfR=surfLevel*gain*(headphones?r:rightSurf.process(r,false));
        // A resin snap can coincide with a wave. Soften just those combined
        // peaks before the final hard ceiling, preserving stereo direction.
        double peak=Math.max(Math.abs(fireL+surfL),Math.abs(fireR+surfR));
        if(peak>.19&&campLevel>0){
            double excess=peak-.19;
            double trim=(.19+.069*excess/(.069+excess))/peak;
            surfL=(fireL+surfL)*trim-fireL;
            surfR=(fireR+surfR)*trim-fireR;
        }
    }
    private int voicing;
    private long bloomAge = -1;
    private long sample;
    private int seed=0x7f4a7c15;
    private final Band water=new Band(), edge=new Band(), air=new Band();
    // All voicing carriers stay below the ordinary speaker microphone guard.
    // The headphone route hears them as a quiet harmonic bed.
    private static final double[][] VOICINGS={
        {220,277,330}, {196,262,330}, {174,233,349}
    };

    WaveMixer(boolean phones){headphones=phones;reset();}
    void setHeadphones(boolean value){headphones=value;}
    /** Optional captured fire beds. The procedural bed remains the fallback. */
    void setFireSamples(short[] first,short[] second){
        ashClip.load(first);logClip.load(second);
    }
    /** Load the optional 64-second, 24 kHz stereo shore recording. */
    void setSurfSamples(short[] pcm){ surfClip.load(pcm); }
    /** Keep shore ambience audible through a temporary microphone gap. */
    void surf(boolean enabled){ surfTarget=enabled?1:0; }
    boolean idle(){return requested==0 && level==0 && responseTarget<.0005 && responseLevel<.0005
        && responseBloomTarget<.0005 && responseBloom<.0005 && campTarget<.0005 && campLevel<.0005
        && surfTarget<.0005 && surfLevel<.0005 && fireTick<.0005;}

    /** Set the quiet, microphone-driven layer. Values are relative estimates.
     *  They are intentionally kept separate from the Deep Waves passage gain. */
    void response(float energy,float rate,float depth,float bloom){
        responseTarget=unit(energy);
        responseRate=unit(rate);
        responseDepth=unit(depth);
        responseBloomTarget=unit(bloom);
    }
    /** Set the optional campfire bed. The caller supplies relative scene values. */
    void camp(boolean enabled,float wind,float heat,float catchLight){
        camp(enabled,wind,heat,catchLight,0,0);
    }
    /** Campfire audio with optional quiet-darkening and signed spatial pan. */
    void camp(boolean enabled,float wind,float heat,float catchLight,float dusk,float pan){
        camp(enabled,wind,heat,catchLight,dusk,pan,"breathing");
    }
    /** Campfire bed with a smooth phase treatment. The stage is descriptive,
     * never a timer or a synthetic pulse source. */
    void camp(boolean enabled,float wind,float heat,float catchLight,float dusk,float pan,String stage){
        double next=enabled?1:0;
        double c=unit(catchLight);
        if(enabled && c>=.23 && campCatchInput<.23) fireTick=Math.max(fireTick,.62);
        if(!enabled)fireTick=0;
        campCatchInput=enabled?c:0;
        campTarget=next;
        campWind=unit(wind);
        campHeat=unit(heat);
        campCatchTarget=unit(catchLight);
        campDusk=unit(dusk);
        campPan=Math.max(-1,Math.min(1,Double.isFinite(pan)?pan:0));
        String s=stage==null?"breathing":stage;
        if("serene".equals(s)){stageQuietTarget=.58;stageSnapTarget=.55;stageShoreTarget=1.10;stageFireTarget=.90;}
        else if("hold".equals(s)){stageQuietTarget=.84;stageSnapTarget=.18;stageShoreTarget=1.08;stageFireTarget=.78;}
        else if("return".equals(s)){stageQuietTarget=.10;stageSnapTarget=1.;stageShoreTarget=.95;stageFireTarget=1.;}
        else if("release".equals(s)){stageQuietTarget=.34;stageSnapTarget=.72;stageShoreTarget=1.02;stageFireTarget=.94;}
        else if("rest".equals(s)){stageQuietTarget=.68;stageSnapTarget=.55;stageShoreTarget=1.06;stageFireTarget=.82;}
        else {stageQuietTarget=0;stageSnapTarget=1.;stageShoreTarget=1.;stageFireTarget=1.;}
    }
    private static double unit(double x){return Double.isFinite(x)?Math.max(0,Math.min(1,x)):0;}

    // Six gentle low-pass sections followed by a low cut. The open speaker
    // version leaves the main detection band clear and rolls off sub-bass.
    private static final class Band {
        double a,b,c,d,e,f,low;
        double process(double x,double cutoff,double floor){
            a+=(x-a)*cutoff; b+=(a-b)*cutoff; c+=(b-c)*cutoff;
            d+=(c-d)*cutoff; e+=(d-e)*cutoff; f+=(e-f)*cutoff;
            low+=(f-low)*floor;
            return f-low;
        }
        void reset(){a=b=c=d=e=f=low=0;}
    }
    void reset(){
        requested=ramp=length=morph=0;
        level=from=bedPhase=pulsePhase=leftPhase=rightPhase=0;
        motifOne=motifTwo=motifThree=bloomPhase=0;
        reactiveOne=reactiveTwo=reactiveThree=reactivePulse=0;
        responseTarget=responseLevel=responseRate=responseDepth=toneColor=responseBloomTarget=responseBloom=0;
        campTarget=campLevel=campWind=campHeat=campDusk=campPan=campCatchTarget=campCatch=campCatchInput=fireTick=0;
        stageQuiet=stageQuietTarget=stageSnap=stageSnapTarget=0;
        stageShore=stageShoreTarget=stageFire=stageFireTarget=1;
        surfTarget=surfLevel=surfL=surfR=0;
        sparkClock=0;anchored=false;surfClip.reset();
        fireL=fireR=campBalance=airSpeed=coalDark=woodHeat=crackle=grain=previous=snapPan=0;
        emberAir.reset();emberBody.reset();leftFire.reset();rightFire.reset();leftSurf.reset();rightSurf.reset();
        bloomAge=-1;
        // Keep the voicing cursor across a stopped passage. A new set does
        // not begin with the same chord after SongPlayer resets its mixer.
        water.reset();edge.reset();air.reset();sample=0;
    }
    private double noise(){
        seed=seed*1664525+1013904223;
        return seed/2147483648.0;
    }
    private static double advance(double p,double hz){
        p+=STEP*hz;
        return p>=2*Math.PI?p-2*Math.PI:p;
    }
    private static double ease(double f){return f*f*(3-2*f);}
    private static short pcm(double x){
        return (short)Math.max(-9000,Math.min(9000,Math.round(32767*x)));
    }
    void render(int cue,short[] out){
        if(cue!=1 && cue!=2)cue=0;
        if(cue==1 && requested==0){
            voicing=(voicing+1)%VOICINGS.length;
            bloomAge=-1;
        }else if(cue==2 && requested!=2){
            bloomAge=0;
        }else if(cue==0 && requested==2){
            bloomAge=-1;
        }
        if((cue==0)!=(requested==0)){
            from=level;ramp=0;length=cue==0?RELEASE:ATTACK;
        }
        requested=cue;
        for(int i=0;i+1<out.length;i+=2){
            if(ramp<length){
                double mix=ease((double)++ramp/length);
                level=from+(cue==0?-from:1-from)*mix;
            }
            if(idle()){out[i]=out[i+1]=0;continue;}
            if(cue==2 && morph<MORPH)morph++;
            if(cue==1 && morph>0)morph--;
            double depth=ease((double)morph/MORPH);
            double beat=6-3*depth;
            // Keep oscillator phases continuous throughout the transition.
            pulsePhase=advance(pulsePhase,beat);
            bedPhase=advance(bedPhase,120);
            leftPhase=advance(leftPhase,180);
            rightPhase=advance(rightPhase,180+beat);
            motifOne=advance(motifOne,VOICINGS[voicing][0]);
            motifTwo=advance(motifTwo,VOICINGS[voicing][1]);
            motifThree=advance(motifThree,VOICINGS[voicing][2]);
            bloomPhase=advance(bloomPhase,headphones?396:220);
            reactiveOne=advance(reactiveOne,196);
            reactiveTwo=advance(reactiveTwo,294);
            reactiveThree=advance(reactiveThree,392);
            reactivePulse=advance(reactivePulse,.34+1.48*responseRate);
            responseLevel+=(responseTarget-responseLevel)*GLIDE;
            responseBloom+=(responseBloomTarget-responseBloom)*GLIDE;
            toneColor+=(responseDepth-toneColor)*GLIDE;
            campLevel+=(campTarget-campLevel)*GLIDE;
            campCatch+=(campCatchTarget-campCatch)*GLIDE;
            stageQuiet+=(stageQuietTarget-stageQuiet)*SCENE_GLIDE;
            stageSnap+=(stageSnapTarget-stageSnap)*SCENE_GLIDE;
            stageShore+=(stageShoreTarget-stageShore)*SCENE_GLIDE;
            stageFire+=(stageFireTarget-stageFire)*SCENE_GLIDE;
            fireTick*=1-1.0/(RATE*.20);
            fireFrame();
            surfFrame();
            sparkClock+=1.0/RATE;if(sparkClock>=64.)sparkClock-=64.;
            if(cue==2 && bloomAge>=0)bloomAge++;
            double t=sample++*STEP;
            double crest=.5+.32*Math.sin(.096*t)+.18*Math.sin(.057*t+1.7);
            double swell=.59+.38*crest+.05*Math.sin(.161*t+.5);
            double body=water.process(noise(),.098,.019);
            double foam=edge.process(noise(),headphones?.36:.104,.064);
            double bed=1.07*body+(.32+.45*crest)*(1-.32*depth)*foam;
            double ripple=headphones?1:1+.095*Math.sin(pulsePhase);
            double motif=(headphones?.011:.009)*(Math.sin(motifOne)+.72*Math.sin(motifTwo)+.48*Math.sin(motifThree));
            double bloom=0;
            if(cue==2 && bloomAge>=0){
                double fade=Math.exp(-((double)bloomAge/RATE)/2.7);
                bloom=(headphones?.017:.016)*Math.min(1,bloomAge/(.22*RATE))*fade*(Math.sin(bloomPhase)+.38*Math.sin(2*bloomPhase));
            }
            // Fixed, low-frequency carriers make this layer easy to keep out
            // of the breath detector. Depth changes the chord balance while
            // cadence changes only a slow shimmer, never a click or prompt.
            double d=toneColor;
            double w1=.60-.25*d, w2=.28+.20*d, w3=.18+.45*d;
            double shimmer=.85+.15*Math.sin(reactivePulse);
            double duck=1-level*(.68-.20*depth);
            double warm=.012*responseBloom*(1-.10*depth)*
                (Math.sin(reactiveOne)*.18+Math.sin(reactiveTwo)*.28+Math.sin(reactiveThree)*.54);
            double reactive=.015*responseLevel*duck*shimmer*
                (w1*Math.sin(reactiveOne)+w2*Math.sin(reactiveTwo)+w3*Math.sin(reactiveThree))+warm;
            double centre=(bed+.012*Math.sin(bedPhase)+motif+bloom)*ripple;
            double gain=level*swell*(headphones?.76:1);
            if(headphones){
                double side=.14*air.process(noise(),.34,.10);
                out[i]=pcm((centre+side+.022*Math.sin(leftPhase))*gain+reactive+fireL+surfL);
                out[i+1]=pcm((centre-side+.022*Math.sin(rightPhase))*gain+reactive+fireR+surfR);
            }else{
                double base=(centre+.016*Math.sin(leftPhase)*ripple)*gain+reactive;
                out[i]=pcm(base+fireL+surfL);out[i+1]=pcm(base+fireR+surfR);
            }
        }
    }
}
