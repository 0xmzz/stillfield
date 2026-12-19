package dev.stillfield.direct;

/** Streaming local ambience and the optional stereo wood-fire recordings. */
final class WaveMixer {
    static final int RATE=24000;
    private static final double STEP=2*Math.PI/RATE;
    // The feature stream already has attack/release smoothing. Interpolate
    // between audio buffers without leaving a long tail after input loss.
    private static final double GLIDE=1-Math.exp(-1.0/(RATE*.028));
    private static final int ATTACK=3*RATE, RELEASE=3*RATE/2, MORPH=5*RATE/2;
    private boolean headphones;
    private int requested, ramp, length, morph;
    private double level, from, bedPhase, pulsePhase, leftPhase, rightPhase;
    private double motifOne, motifTwo, motifThree, bloomPhase;
    private double reactiveOne, reactiveTwo, reactiveThree, reactivePulse;
    private double responseTarget, responseLevel, responseRate, responseDepth, toneColor, responseBloomTarget, responseBloom;
    private double campTarget, campLevel, campWind, campHeat, campDusk, campPan;
    private double campCatchTarget, campCatch, campCatchInput, fireTick;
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
        private final Section lo1=new Section(600,.51764,false),lo2=new Section(600,.70711,false),
                lo3=new Section(600,1.93185,false),hi1=new Section(3880,.51764,true),
                hi2=new Section(3880,.70711,true),hi3=new Section(3880,1.93185,true);
        double process(double x,boolean headphones){
            // No sharp transient can drive the PCM limiter at normal gain.
            double dry=x/Math.sqrt(1+24*x*x);
            if(headphones)return dry*.91;
            double bass=lo3.process(lo2.process(lo1.process(dry))),detail=hi3.process(hi2.process(hi1.process(dry)));
            double wet=.94*bass+1.23*detail;
            // Keep crest headroom on rare coincident snaps, before the
            // common output limiter. The detector gate sees the final mix.
            if(Math.abs(wet)<=.165)return wet;
            double over=Math.abs(wet)-.165;
            return Math.copySign(.165+.086*over/(.086+over),wet);
        }
        void reset(){lo1.reset();lo2.reset();lo3.reset();hi1.reset();hi2.reset();hi3.reset();}
    }
    private final FireLoop ashClip=new FireLoop(),logClip=new FireLoop();
    private final HearthChannel leftFire=new HearthChannel(),rightFire=new HearthChannel();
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
        coalDark+=(campDusk-coalDark)*GLIDE;
        woodHeat+=(campHeat-woodHeat)*GLIDE;
        ashClip.next();logClip.next();
        double source=woodNoise();
        double puff=emberAir.process(source,.186,.035),rumble=emberBody.process(woodNoise(),.123,.023);
        double hot=woodHeat*(1-.65*coalDark);
        if(woodNoise()>1.-2*(1.9+3.1*hot+5.6*campCatch)/RATE){
            crackle=.052+.044*woodNoise()+.047*campCatch;snapPan=.49*woodNoise();
        }
        previous=grain;grain+=.66*(woodNoise()-grain);
        double tick=(grain-.55*previous)*(crackle+.015*fireTick);
        crackle*=.9938;
        double fireBody=(.12+.057*hot+.13*campCatch)*rumble;
        double rush=(.29*airSpeed+.13*campCatch+.105*fireTick)*puff;
        double stereo=campBalance*(.50*airSpeed+.28*campCatch);
        double night=1-.50*coalDark;
        double burn=(.67+.12*hot+.17*campCatch)*night;
        double ash=.44+.10*coalDark+.10*campCatch;
        double left=logClip.l*burn+ashClip.l*ash+fireBody*night+
                (rush+.22*ashClip.l*airSpeed)*(1-stereo)+tick*(1-snapPan);
        double right=logClip.r*burn+ashClip.r*ash+fireBody*night+
                (rush+.22*ashClip.r*airSpeed)*(1+stereo)+tick*(1+snapPan);
        fireL=campLevel*leftFire.process(left,headphones);
        fireR=campLevel*rightFire.process(right,headphones);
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

    WaveMixer(boolean phones){headphones=phones;}
    void setHeadphones(boolean value){headphones=value;}
    /** Optional captured fire beds. The procedural bed remains the fallback. */
    void setFireSamples(short[] first,short[] second){
        ashClip.load(first);logClip.load(second);
    }
    boolean idle(){return requested==0 && level==0 && responseTarget<.0005 && responseLevel<.0005
        && responseBloomTarget<.0005 && responseBloom<.0005 && campTarget<.0005 && campLevel<.0005
        && fireTick<.0005;}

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
        fireL=fireR=campBalance=airSpeed=coalDark=woodHeat=crackle=grain=previous=snapPan=0;
        emberAir.reset();emberBody.reset();leftFire.reset();rightFire.reset();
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
            fireTick*=1-1.0/(RATE*.20);
            fireFrame();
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
                out[i]=pcm((centre+side+.022*Math.sin(leftPhase))*gain+reactive+fireL);
                out[i+1]=pcm((centre-side+.022*Math.sin(rightPhase))*gain+reactive+fireR);
            }else{
                double base=(centre+.016*Math.sin(leftPhase)*ripple)*gain+reactive;
                out[i]=pcm(base+fireL);out[i+1]=pcm(base+fireR);
            }
        }
    }
}
