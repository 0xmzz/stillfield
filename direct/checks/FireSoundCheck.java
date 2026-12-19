package dev.stillfield.direct;

import java.io.*;
import java.nio.*;
import java.nio.file.*;

/** Offline campfire check and optional 24 kHz interleaved stereo PCM export. */
public final class FireSoundCheck {
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    private static double rms(short[] a,int from,int to){
        double sum=0; int start=from*WaveMixer.RATE*2,end=to*WaveMixer.RATE*2;
        for(int i=start;i<end;i+=2)sum+=(double)a[i]*a[i];
        return Math.sqrt(sum/((end-start)/2))/32768.;
    }
    private static short[] render(boolean phones){return render(phones,null,null);}
    private static short[] render(boolean phones,short[] fire1,short[] fire2){
        WaveMixer m=new WaveMixer(phones); short[] frame=new short[960];
        if(fire1!=null||fire2!=null)m.setFireSamples(fire1,fire2);
        short[] all=new short[WaveMixer.RATE*10*2]; int at=0;
        for(int tick=0;tick<10*50;tick++){
            double sec=tick/50.;
            if(sec<1){m.camp(false,0,0,0);}
            else if(sec<4){m.camp(true,.25f,.30f,0);}
            else if(sec<6){m.camp(true,.92f,.78f,0);}
            else if(sec<6.12){m.camp(true,.70f,.95f,.95f);}
            else if(sec<7.5){m.camp(true,.45f,.65f,0);}
            else {m.camp(false,0,0,0);}
            m.render(0,frame);System.arraycopy(frame,0,all,at,frame.length);at+=frame.length;
        }
        return all;
    }
    private static void writeStereo(Path path,short[] stereo)throws IOException{
        ByteBuffer b=ByteBuffer.allocate(stereo.length*2).order(ByteOrder.LITTLE_ENDIAN);
        b.asShortBuffer().put(stereo);
        Files.write(path,b.array());
    }
    private static short[] readPcm(Path path)throws IOException{
        byte[] pcm=Files.readAllBytes(path);int usable=pcm.length&~3;short[] out=new short[usable/2];
        for(int i=0;i<usable;i+=2)out[i/2]=(short)((pcm[i]&255)|((pcm[i+1]&255)<<8));
        return out;
    }
    private static void loopCheck(Path path,short[] fire1,short[] fire2)throws IOException{
        short[] frame=new short[960];
        WaveMixer m=new WaveMixer(false);
        m.setFireSamples(fire1,fire2);
        long sum=0,power=0,n=0;
        int peak=0;
        try(OutputStream stream=new BufferedOutputStream(Files.newOutputStream(path))){
            for(int k=0;k<120*50;k++){
                double t=k/50.;
                float wind=t<4||t>42?0:(float)Math.pow(Math.max(0,Math.sin(t*1.9)),2);
                float ignition=t>5&&t<43?(float)Math.pow(Math.max(0,Math.sin(t*1.9-1.6)),4):0;
                float dusk=(float)Math.max(0,Math.min(1,Math.min((t-13)/3.,(25-t)/3.)));
                m.camp(t<119,wind,.63f,ignition,dusk,(float)Math.sin(.96*t));
                m.render(0,frame);
                for(short v:frame){
                    n++;sum+=v;power+=(long)v*v;peak=Math.max(peak,Math.abs((int)v));
                    stream.write(v&255);stream.write((v>>8)&255);
                    if(t>119.5)check(v==0,"residual output after stop");
                }
            }
        }
        check(Math.abs((double)sum/n)<4,"DC offset");
        check(peak<9000,"speaker mix reaches hard limiter");
        System.out.printf("120s output RMS %.5f, DC %.3f counts, peak %d%n",Math.sqrt((double)power/n)/32768.,(double)sum/n,peak);
    }
    public static void main(String[] args)throws Exception{
        short[] fire1=args.length>2?readPcm(Paths.get(args[1])):null;
        short[] fire2=args.length>2?readPcm(Paths.get(args[2])):null;
        short[] pcm=fire1==null?render(false):render(false,fire1,fire2);
        short[] phones=fire1==null?render(true):render(true,fire1,fire2);
        check(rms(pcm,0,1)==0,"speaker idle is not silent");
        double ember=rms(pcm,1,4),gust=rms(pcm,4,6),catchBed=rms(pcm,6,7);
        check(ember>.0008&&gust>.0008&&catchBed>.0008,"campfire bed missing");
        check(gust>ember*.65,"gust collapsed the bed");
        int peak=0;for(short v:pcm)peak=Math.max(peak,Math.abs((int)v));
        check(peak<=9000,"campfire clipped");
        check(rms(pcm,9,10)<gust*.30,"campfire release too long");
        check(rms(phones,0,1)==0 && rms(phones,9,10)==0,"headphone tail or startup");
        double headphoneRms=rms(phones,1,4);
        System.out.printf("Fire levels · ember %.5f · gust %.5f · catch %.5f · phones %.5f%n",ember,gust,catchBed,headphoneRms);
        check(headphoneRms>ember*.65,"missing headphone texture");
        double channelDelta=0;
        for(int i=WaveMixer.RATE*2;i<WaveMixer.RATE*4*2;i+=2)
            channelDelta+=Math.abs((double)pcm[i]-pcm[i+1]);
        check(channelDelta>1,"speaker bed has no stereo texture");
        for(short v:phones)check(Math.abs((int)v)<9000,"headphone clipped");
        if(args.length>3)loopCheck(Paths.get(args[3]),fire1,fire2);
        if(args.length>0)writeStereo(Paths.get(args[0]),pcm);
        System.out.printf("FireSoundCheck passed · ember %.5f · gust %.5f · peak %d%n",ember,gust,peak);
    }
}
